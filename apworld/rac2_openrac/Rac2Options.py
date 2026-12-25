from Options import (
    DeathLink,
    StartInventoryPool,
    PerGameCommonOptions,
    Choice,
    DefaultOnToggle,
    Toggle,
    Range,
)
from dataclasses import dataclass


class StartingWeapons(Choice):
    """Randomize what two weapons you start the game with.
    Vanilla: Start with the Lancer and Gravity Bomb.
    Balanced: Start with two random weapons that are relatively balanced.
    Non-Broken: Start with two random weapons besides RYNO II and Zodiac.
    Unrestricted: Start with any two non-upgraded weapons.
    """
    display_name = "Starting Weapons"
    option_vanilla = 0
    option_balanced = 1
    option_non_broken = 2
    option_unrestricted = 3
    default = 0


class RandomizeGadgetronVendor(Toggle):
    """Randomize what items appear at the Gadgetron vendor on Barlow."""
    display_name = "Randomize Gadgetron Vendor"


class RandomizeMegacorpVendor(Toggle):
    """ Randomize what items appear at the Megacorp vendor. New items will get added as you visit more planets.
    When enabled, you can switch between buying items and buying ammo by pressing up/down when in the vendor."""
    display_name = "Randomize Megacorp Vendor"


class RandomizeArmorVendor(Toggle):
    """ Randomize what items appear at the armor vendors, and add the four armors to the item pool. The best armor
    you have received is worn. Each of the four slots is for sale at every armor vendor once you have the coordinates
    of the planet that starts selling it (Dobbo, Boldan, Snivelak and Grelbin), for the armor's own price. The
    1,000,000 bolt slot holds an item needed to finish the game only with Exclude Very Expensive Items off."""
    display_name = "Randomize Armor Vendor"


class ProgressiveArmor(Toggle):
    """ With Randomize Armor Vendor: the item pool has four Armor Upgrades in place of the four armors. Each one gives
    you the next armor: Tetrafiber, Duraplate, Electrosteel, then Carbonox. Does nothing without Randomize Armor
    Vendor."""
    display_name = "Progressive Armor"


class ExcludeVeryExpensiveItems(DefaultOnToggle):
    """Exclude RYNO II and Zodiac from the randomization leaving them at their vanilla locations.
    This will only take effect if the corresponding vendors are randomized.
    With Randomize Armor Vendor, it also keeps items needed to finish the game out of the 1,000,000 bolt armor slot."""
    display_name = "Exclude Very Expensive Items"


class SkipWupashNebula(DefaultOnToggle):
    """Skips the Wupash Nebula ship section that appears when first traveling to Maktar Nebula."""
    display_name = "Skip Wupash Nebula"


class EnableBoltMultiplier(Toggle):
    """Enables the bolt multiplier feature without being in New Game+."""
    display_name = "Enable Bolt Multiplier"


class NoRevisitRewardChange(Toggle):
    """In the vanilla game, rewards given when killing enemies change when you come back to a previously visited planet
    (bolts & experience). Enabling this option removes this behavior, making the experience and bolts obtained more
    stable throughout the seed.
    """
    display_name = "Remove Revisit Rewards Change"


class NoKillRewardDegradation(Toggle):
    """In the vanilla game, rewards given by a specific enemy decrease each time you kill it (bolts & experience).
    Enabling this option removes this behavior, making the experience and bolts obtained more stable throughout
    the seed.
    """
    display_name = "Remove Kill Rewards Degradation"


class NoArenaRewardDegradation(Toggle):
    """In the vanilla game, the experience an arena challenge's enemies give decreases once you have killed enough of
    them in that challenge, and is small to begin with (about 1 to 3 points a kill). Enabling this option removes
    this behavior and gives every arena kill as much as the planet's other enemies, about 4 points on Maktar Nebula
    and 12 on Joba (5 in its timed swarm challenges). A boss gives its own experience as in the game.
    Arena bolts are a fixed amount either way.
    """
    display_name = "Remove Arena Rewards Degradation"


class ChallengeModeBoltRewards(Toggle):
    """In the vanilla game, arena challenges, hoverbike races and spaceship challenges pay ten times as many bolts in
    challenge mode (New Game+). Enabling this option makes them pay that from the start, without challenge mode.
    So do the Mystics who buy crystals on Tabora and moonstones on Grelbin (10,000 bolts each, not 1,000).
    Winning one again still pays less each time."""
    display_name = "Challenge Mode Bolt Rewards"


class PlatinumBoltPackSize(Range):
    """How many platinum bolts each Platinum Bolt item gives. Larger packs mean fewer Platinum Bolt items in the pool
    (enough for all 40 and some more); Bolt Packs take the places left over. At 1 the pool has the game's 40."""
    display_name = "Platinum Bolt Pack Size"
    range_start = 1
    range_end = 40
    default = 1


class FreeChallengeSelection(Toggle):
    """Makes all hoverbike and spaceship challenges selectable right away, which means you don't have to win a
    challenge to access the next one."""
    display_name = "Free Challenge Selection"


class NanotechExperienceMultiplier(Range):
    """A multiplier applied to experience gained for Nanotech levels, in percent."""
    display_name = "Nanotech XP Multiplier"
    range_start = 20
    range_end = 600
    default = 100


class WeaponExperienceMultiplier(Range):
    """A multiplier applied to experience gained for weapon levels, in percent."""
    display_name = "Weapon XP Multiplier"
    range_start = 30
    range_end = 600
    default = 100


class ExtraSpaceshipChallengeLocations(Toggle):
    """In the vanilla game, only the first challenge and the race challenge completed perfectly give an item as a
    reward. If enabled, this option makes all spaceship challenges reward an item on first completion."""
    display_name = "Extra Spaceship Challenge Locations"


class ExtraHoverbikeRaceLocations(Toggle):
    """In the vanilla game, only the first hoverbike race on Barlow and on Joba gives an item. If enabled, the other
    four races on each planet give an item the first time they are won, and their places add bolt packs to the pool."""
    display_name = "Extra Hoverbike Race Locations"


class ExtraArenaChallengeLocations(Toggle):
    """In the vanilla game, only the first arena challenge on Maktar and the first two on Joba give an item. If
    enabled, every other arena challenge gives an item the first time it is won, their places add bolt packs to the
    pool, and every arena challenge can be chosen from the start (the New Game+ ones aside; the Heavy Lancer and Mini-Nuke ones show once that weapon is upgraded)."""
    display_name = "Extra Arena Challenge Locations"


class ExtendWeaponProgression(Toggle):
    """If enabled, make all weapon tiers obtainable through weapon experience. This means LV2 (orange) weapons can
    upgrade into LV3 (yellow) weapons, which can then upgrade into LV4 (blue) weapons.
    This effectively makes all weapons that are usually restricted to NG+ available with enough grinding."""
    display_name = "Extended Weapon Progression"


class FirstPersonModeGlitchInLogic(Choice):
    """Determines if logic should take first person mode glitches into account when evaluating which locations are
    reachable. Various difficulty levels can be picked:
    - Easy: simple climbs (e.g. getting the Platinum Bolt near Oozla scientist)
    - Medium: harder climbs and basic lateral movement (e.g. Getting to the Notak Worker Bots without the Heli-pack nor the Thermanator)
    - Hard: full navigation following walls (e.g. Getting to the Mutated Protopet only with the Infiltrator)"""
    display_name = "First Person Mode Glitch In Logic"
    option_disabled = 0
    option_easy = 1
    option_medium = 2
    option_hard = 3
    default = 0


@dataclass
class Rac2Options(PerGameCommonOptions):
    start_inventory_from_pool: StartInventoryPool
    death_link: DeathLink
    starting_weapons: StartingWeapons
    randomize_megacorp_vendor: RandomizeMegacorpVendor
    randomize_gadgetron_vendor: RandomizeGadgetronVendor
    randomize_armor_vendor: RandomizeArmorVendor
    progressive_armor: ProgressiveArmor
    exclude_very_expensive_items: ExcludeVeryExpensiveItems
    skip_wupash_nebula: SkipWupashNebula
    enable_bolt_multiplier: EnableBoltMultiplier
    no_revisit_reward_change: NoRevisitRewardChange
    no_kill_reward_degradation: NoKillRewardDegradation
    no_arena_reward_degradation: NoArenaRewardDegradation
    challenge_mode_bolt_rewards: ChallengeModeBoltRewards
    pack_size_platinum_bolts: PlatinumBoltPackSize
    free_challenge_selection: FreeChallengeSelection
    nanotech_xp_multiplier: NanotechExperienceMultiplier
    weapon_xp_multiplier: WeaponExperienceMultiplier
    extra_spaceship_challenge_locations: ExtraSpaceshipChallengeLocations
    extra_hoverbike_race_locations: ExtraHoverbikeRaceLocations
    extra_arena_challenge_locations: ExtraArenaChallengeLocations
    extend_weapon_progression: ExtendWeaponProgression
    first_person_mode_glitch_in_logic: FirstPersonModeGlitchInLogic
