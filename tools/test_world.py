"""Exercise the native world against an official Archipelago checkout, including restrictive fill."""
import argparse
import importlib.util
import hashlib
import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--archipelago',required=True,type=Path)
parser.add_argument('--deps',type=Path)
args=parser.parse_args()
root=Path(__file__).resolve().parents[1]
if args.deps: sys.path.insert(0,str(args.deps.resolve()))
sys.path.insert(0,str(args.archipelago.resolve()))
os.environ['AP_TEST_WORLDS']='rac2_openrac'
os.environ['SKIP_REQUIREMENTS_UPDATE']='1'
destination=args.archipelago/'worlds/rac2_openrac'
shutil.copytree(root/'apworld/rac2_openrac',destination,dirs_exist_ok=True)

from worlds.rac2_openrac import Rac2World
from worlds.rac2_openrac.native import OPTION_KEYS, validate_slot_data
from test.general import call_all, gen_steps, setup_multiworld
from Fill import distribute_items_restrictive
import yaml


class WorldTest(unittest.TestCase):
    def test_original_yaml_and_slot_data(self):
        template=yaml.safe_load((root/'templates/ArchipelagoRAC2.yaml').read_text(encoding='utf-8'))
        options=template['Ratchet & Clank 2']
        self.assertTrue(set(OPTION_KEYS)<=set(options))
        multi=setup_multiworld(Rac2World,seed=12345,options=options)
        multi.seed_name='test-seed'
        world=multi.worlds[1]
        data=world.fill_slot_data()
        self.assertEqual(set(data)-{'openrac'},set(OPTION_KEYS))
        self.assertEqual(validate_slot_data(data),data)
        self.assertEqual(data['openrac']['target'],'rac2')
        self.assertEqual(data['openrac']['supported_discs'],['ntsc','pal','ntsc2'])
        self.assertEqual(len(data['openrac']['starting_weapon_ids']),2)
        self.assertGreaterEqual(len([i for i in data['openrac']['starting_items'] if 201<=i<=220]),3)
        with tempfile.TemporaryDirectory() as output:
            world.generate_output(output)
            paths=list(Path(output).glob('*.aprac2openrac.json'))
            self.assertEqual(len(paths),1)
            self.assertEqual(json.loads(paths[0].read_text()),data)
            self.assertEqual(list(Path(output).glob('*.iso')),[])

    def test_weapon_vendor_logic_and_fill(self):
        for mode in range(4):
            for vendors in (False,True):
                with self.subTest(mode=mode,vendors=vendors):
                    options=dict(starting_weapons=mode, randomize_megacorp_vendor=vendors,
                                 randomize_gadgetron_vendor=vendors, randomize_armor_vendor=vendors, extra_spaceship_challenge_locations=vendors,
                                 extra_hoverbike_race_locations=vendors, extra_arena_challenge_locations=vendors,
                                 first_person_mode_glitch_in_logic=mode, enable_bolt_multiplier=True,
                                 nanotech_xp_multiplier=20, weapon_xp_multiplier=600)
                    multi=setup_multiworld(Rac2World,seed=8675309+mode,options=options)
                    multi.seed_name='fill-test'
                    distribute_items_restrictive(multi)
                    self.assertTrue(multi.can_beat_game())
                    self.assertFalse(multi.get_unfilled_locations())
                    data=multi.worlds[1].fill_slot_data()
                    self.assertEqual(len(data['openrac']['active_locations']),155 if vendors else 114)
                    self.assertEqual(data['enable_bolt_multiplier'],1)
                    self.assertEqual(data['nanotech_xp_multiplier'],20)

    def test_armor_vendor(self):
        # The armors in the pool, a place at each slot, and the 1,000,000 bolt one progression only with
        # Exclude Very Expensive Items off.
        armors={'Tetrafiber Armor','Duraplate Armor','Electrosteel Armor','Carbonox Armor'}
        from BaseClasses import CollectionState
        for seed in range(12):
            with self.subTest(seed=seed):
                multi=setup_multiworld([Rac2World,Rac2World],seed=seed,options=[dict(randomize_armor_vendor=True),{}])
                multi.seed_name='armor-test'
                world=multi.worlds[1]
                names=[item.name for item in multi.itempool if item.player==1]
                self.assertTrue(all(names.count(a)==1 for a in armors))
                self.assertFalse(any(item.name in armors for item in multi.itempool if item.player==2))
                distribute_items_restrictive(multi)
                self.assertTrue(multi.can_beat_game())
                dear=multi.get_location('Grelbin: Armor Vendor - Carbonox Armor',1)
                self.assertFalse(dear.item.advancement)
                self.assertFalse(dear.item_rule(world.create_item('Swingshot')))
                data=world.fill_slot_data()
                self.assertTrue({350,351,352,353}<=set(data['openrac']['active_locations']))
                self.assertFalse({350,351,352,353}&set(multi.worlds[2].fill_slot_data()['openrac']['active_locations']))

    def test_armor_vendor_reach(self):
        # A slot takes its planet's coordinates and one armor vendor the player can reach: Dobbo's with nothing,
        # Boldan's with the Levitator, Snivelak's and Grelbin's with theirs. Without one of those, none.
        from BaseClasses import CollectionState
        multi=setup_multiworld(Rac2World,seed=1,options=dict(randomize_armor_vendor=True))
        world=multi.worlds[1]
        slots={planet:multi.get_location(f'{planet}: Armor Vendor - {armor} Armor',1) for planet,armor in
               (('Dobbo','Tetrafiber'),('Boldan','Duraplate'),('Snivelak','Electrosteel'),('Grelbin','Carbonox'))}
        reach={'Dobbo':(),'Boldan':('Levitator',),'Snivelak':('Swingshot','Grindboots','Dynamo','Gravity Boots'),
               'Grelbin':('Glider','Infiltrator')}
        def open_with(names):
            state=CollectionState(multi)
            for item in list(state.prog_items[1]):del state.prog_items[1][item]
            for name in names:state.collect(world.create_item(name),True)
            return {planet for planet,slot in slots.items() if slot.can_reach(state)}
        for there,items in reach.items():
            for sold in slots:
                planets=[f'{p} Coordinates' for p in {there,sold}]
                self.assertIn(sold,open_with(planets+list(items)))
                self.assertEqual({there,sold},open_with(planets+list(items)))
            for missing in items:
                self.assertEqual(set(),open_with([f'{there} Coordinates']+[i for i in items if i!=missing]))

    def test_very_expensive_armor_slot(self):
        # Exclude Very Expensive Items off: the 1,000,000 bolt slot may hold an item needed, and does in some seeds.
        needed=0
        for seed in range(40):
            multi=setup_multiworld(Rac2World,seed=seed,options=dict(randomize_armor_vendor=True,exclude_very_expensive_items=False))
            multi.seed_name='armor-test'
            dear=multi.get_location('Grelbin: Armor Vendor - Carbonox Armor',1)
            self.assertTrue(dear.item_rule(multi.worlds[1].create_item('Swingshot')))
            distribute_items_restrictive(multi)
            self.assertTrue(multi.can_beat_game())
            needed+=dear.item.advancement
        self.assertGreater(needed,0)

    def test_platinum_bolt_pack_size(self):
        # The game's 40 Platinum Bolts of 1; larger packs, enough for all 40, with Bolt Packs in the places left over.
        pools={}
        for size,packs in ((1,40),(2,31),(3,21),(4,16),(5,13),(10,7),(40,3)):
            with self.subTest(size=size):
                multi=setup_multiworld(Rac2World,seed=size,options=dict(pack_size_platinum_bolts=size))
                multi.seed_name='platinum-test'
                names=[item.name for item in multi.itempool]
                self.assertEqual(names.count('Platinum Bolt'),packs)
                self.assertTrue(size==1 or packs*size>=40)
                pools[size]=(len(names),names.count('Bolt Pack')+packs)
                self.assertEqual(pools[size],pools[1])
                distribute_items_restrictive(multi)
                self.assertTrue(multi.can_beat_game())
                self.assertEqual(multi.worlds[1].fill_slot_data()['pack_size_platinum_bolts'],size)

    def test_platinum_bolts_fit(self):
        # The 40 fit the places of every mix of the options that change the places or the items.
        from itertools import product
        least=40
        for start,megacorp,gadgetron,dear,armor,extra in product((0,1,2,3),(0,1),(0,1),(0,1),(0,1),(0,1)):
            options=dict(starting_weapons=start,randomize_megacorp_vendor=megacorp,randomize_gadgetron_vendor=gadgetron,
                         exclude_very_expensive_items=dear,randomize_armor_vendor=armor,extra_spaceship_challenge_locations=extra,
                         extra_hoverbike_race_locations=extra,extra_arena_challenge_locations=extra)
            for seed in (1,2):
                multi=setup_multiworld(Rac2World,seed=seed,options=options)
                self.assertEqual(len(multi.itempool),len([l for l in multi.get_unfilled_locations(1) if not l.is_event]))
                least=min(least,[item.name for item in multi.itempool].count('Platinum Bolt'))
        self.assertEqual(least,40)

    def test_progressive_armor(self):
        # Four Armor Upgrades in place of the armors, less those started with; nothing without the vendor's option.
        armors={'Tetrafiber Armor','Duraplate Armor','Electrosteel Armor','Carbonox Armor'}
        for options,start,upgrades in ((dict(randomize_armor_vendor=True,progressive_armor=True),{},4),
                                       (dict(randomize_armor_vendor=True,progressive_armor=True),{'Armor Upgrade':1,'Duraplate Armor':1},2),
                                       (dict(progressive_armor=True),{},0)):
            for seed in range(4):
                with self.subTest(options=options,start=start,seed=seed):
                    multi=setup_multiworld(Rac2World,('generate_early',),seed,options=options)
                    for name,n in start.items():
                        for _ in range(n):multi.push_precollected(multi.worlds[1].create_item(name))
                    for step in gen_steps[1:]:call_all(multi,step)
                    multi.seed_name='armor-test'
                    names=[item.name for item in multi.itempool]
                    self.assertEqual(names.count('Armor Upgrade'),upgrades)
                    self.assertFalse(armors&set(names))
                    distribute_items_restrictive(multi)
                    self.assertTrue(multi.can_beat_game())
                    self.assertFalse(multi.get_unfilled_locations())
                    self.assertEqual(multi.worlds[1].fill_slot_data()['progressive_armor'],1)

    def test_snivelak_rescue_angela_glitch_levels(self):
        # With the first-person glitch in logic from easy up, Rescue Angela needs only the
        # Swingshot, as the other Snivelak checks do (the rule once read `>+`, which is `> +1`).
        from BaseClasses import CollectionState
        full=['Swingshot','Grindboots','Gravity Boots','Dynamo']
        for mode,needs_all in ((0,True),(1,False),(2,False),(3,False)):
            with self.subTest(mode=mode):
                multi=setup_multiworld(Rac2World,seed=4242,options=dict(first_person_mode_glitch_in_logic=mode))
                world=multi.worlds[1]
                location=multi.get_location('Snivelak: Rescue Angela',1)
                state=CollectionState(multi)
                state.collect(world.create_item('Swingshot'),True)
                self.assertEqual(location.access_rule(state),not needs_all)
                for name in full[1:]:state.collect(world.create_item(name),True)
                self.assertTrue(location.access_rule(state))

    def test_maktar_jamming_array_pb_glitch_levels(self):
        # The Tractor Beam at every level; with No Glitches, Heli-Pack or Thruster-Pack too.
        from BaseClasses import CollectionState
        for mode in range(4):
            for jump in ('Heli-Pack','Thruster-Pack'):
                with self.subTest(mode=mode,jump=jump):
                    multi=setup_multiworld(Rac2World,seed=4242,options=dict(first_person_mode_glitch_in_logic=mode))
                    world=multi.worlds[1]
                    location=multi.get_location('Maktar: Jamming Array - Platinum Bolt',1)
                    state=CollectionState(multi)
                    state.collect(world.create_item(jump),True)
                    self.assertFalse(location.access_rule(state))
                    state=CollectionState(multi)
                    state.collect(world.create_item('Tractor Beam'),True)
                    self.assertEqual(location.access_rule(state),mode>=1)
                    state.collect(world.create_item(jump),True)
                    self.assertTrue(location.access_rule(state))

    def test_logic_doc_is_current(self):
        # LOGIC.md is generated from the rules (tools/generate_logic_doc.py): rerun it after a change.
        spec=importlib.util.spec_from_file_location('generate_logic_doc',root/'tools/generate_logic_doc.py')
        doc=importlib.util.module_from_spec(spec);spec.loader.exec_module(doc)
        expected=doc.render(*doc.load_world(args.archipelago))
        self.assertEqual((root/'LOGIC.md').read_text(encoding='utf-8'),expected,
                         'LOGIC.md is out of date: run tools/generate_logic_doc.py')

    def test_two_slots(self):
        multi=setup_multiworld([Rac2World,Rac2World],seed=999,
                               options=[dict(randomize_megacorp_vendor=True),dict(starting_weapons=3)])
        multi.seed_name='two-slots'
        distribute_items_restrictive(multi)
        self.assertTrue(multi.can_beat_game())
        self.assertEqual([multi.worlds[p].fill_slot_data()['openrac']['player'] for p in (1,2)],[1,2])
        self.assertTrue(any(loc.item.player!=loc.player for loc in multi.get_filled_locations()))


unittest.main(argv=[sys.argv[0]],verbosity=2)
