"""Play the mod's client in real Archipelago rooms: seeds generated with APRac2's own rac2.apworld, served by
Archipelago's MultiServer, joined by tests/room_client.cpp (build/room_client).

--archipelago is an Archipelago checkout with APRac2 in worlds/rac2 (or custom_worlds/rac2.apworld), and without
the old rac2_openrac APWorld, which has the same game name."""
import argparse
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

GAME = 'Ratchet & Clank 2'
EXTRA = dict(extra_spaceship_challenge_locations=True, extra_arena_challenge_locations=True,
             extra_hoverbike_race_locations=True)
ROOMS = {
    'defaults': {},
    'everything': dict(EXTRA, randomize_megacorp_vendor=True, randomize_gadgetron_vendor=True, death_link=True,
                       exclude_very_expensive_items=False, starting_weapons='unrestricted',
                       glitch_logic_difficulty='expert', extend_weapon_progression=True, free_challenge_selection=True,
                       nanotech_xp_multiplier=600, weapon_xp_multiplier=30, start_inventory={'Heli-Pack': 1},
                       victory_conditions=['Defeat the Mutated Protopet', 'Get all Platinum Bolts', 'Get all Weapons',
                                           'Get all Gadgets']),
    'collector': dict(randomize_megacorp_vendor=True, victory_conditions=['Get all Weapons', 'Get all Gadgets']),
    'no goal': dict(EXTRA, victory_conditions=[]),
}


def play(args, name, options, folder):
    folder.mkdir()
    env = dict(os.environ, SKIP_REQUIREMENTS_UPDATE='1', PYTHONUTF8='1')
    players = folder / 'players'
    players.mkdir()
    (players / 'Tester.yaml').write_text(json.dumps({'name': 'Tester', 'game': GAME, GAME: options}), encoding='utf-8')
    made = subprocess.run([sys.executable, 'Generate.py', '--player_files_path', players, '--outputpath', folder,
                           '--spoiler', '1'], cwd=args.archipelago, env=env, stdin=subprocess.DEVNULL,
                          capture_output=True, text=True, encoding='utf-8')
    zips = list(folder.glob('AP_*.zip'))
    if made.returncode or len(zips) != 1:
        raise RuntimeError(f'{name}: no seed\n{made.stdout[-3000:]}{made.stderr[-3000:]}')
    with zipfile.ZipFile(zips[0]) as archive:
        data = next(n for n in archive.namelist() if n.endswith('.archipelago'))
        archive.extract(data, folder)
        spoiler = archive.read(next(n for n in archive.namelist() if n.endswith('_Spoiler.txt'))).decode('utf-8-sig')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    # To a file: a pipe nobody reads fills up and stops the server.
    output = open(folder / 'server.log', 'w+', encoding='utf-8')
    server = subprocess.Popen([sys.executable, 'MultiServer.py', '--host', '127.0.0.1', '--port', str(port),
                               '--disable_save', str(folder / data)], cwd=args.archipelago, env=env,
                              stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT)
    try:
        for _ in range(600):  # it loads every installed world first
            with socket.socket() as probe:
                if server.poll() is not None or probe.connect_ex(('127.0.0.1', port)) == 0:
                    break
            time.sleep(0.1)
        ran = subprocess.run([args.client, f'ws://127.0.0.1:{port}', 'Tester'], capture_output=True, text=True,
                             encoding='utf-8', timeout=60)
    finally:
        server.kill()
        server.wait()
        output.seek(0)
        log = output.read()
        output.close()
    if ran.returncode:
        raise RuntimeError(f'{name}: {ran.stderr}\n{log[-2000:]}')
    state = json.loads(ran.stdout)
    joined, played = state['joined'], state['played']
    count = len(joined['active_locations'])
    extra = sum(211 <= n <= 264 for n in joined['active_locations'])
    assert joined['error'] == played['error'] == '', name
    assert all('item_name' in s and 'player_name' in s for s in joined['scouts'].values()), f'{name}: unnamed items'
    assert extra == (28 if options.get('extra_arena_challenge_locations') else 0), (name, extra)
    # One item from each location, and the ones the slot starts with (two weapons, three coordinates at least).
    start = len(joined['items'])
    assert start >= 5 and len(played['items']) == start + count, (name, start, len(played['items']), count)
    goals = options.get('victory_conditions') or ['Defeat the Mutated Protopet']
    assert sorted(joined['options']['victory_conditions']) == sorted(goals), (name, joined['options'])
    for key, value in options.items():
        if key in joined['options'] and key != 'victory_conditions':
            assert joined['options'][key] == int(value), (name, key)
    # Every item the item goals ask for is in the seed.
    native = Path(__file__).resolve().parents[1].joinpath('src/native_data.hpp').read_text(encoding='utf-8')
    wanted = json.loads(native[native.index('APDATA(') + 7:native.rindex(')APDATA')])['goals']
    got = [row['item'] for row in played['items']]
    # The Protopet's own item, which the server never sends (session.hpp protopet_item): as the spoiler has it.
    held = next((line.split('Mutated Protopet: ', 1)[1].strip() for line in spoiler.splitlines()
                 if line.startswith('Yeedil: Defeat Mutated Protopet: ')), None)
    names = {row['id']: row['name'] for row in json.loads(native[native.index('APDATA(') + 7:native.rindex(')APDATA')])['items']}
    held = held if held in names.values() and held != 'Bolt Pack' else None
    assert names.get(state['protopet_item']) == held, (name, held, state['protopet_item'])
    if held:
        got.append(state['protopet_item'])
    for goal in goals:
        assert set(wanted.get(goal, ())) <= set(got), (name, goal, 'cannot be met')
        assert goal != 'Get all Platinum Bolts' or got.count(301) >= 40, (name, goal, got.count(301))
    assert 'has completed their goal' in log, f'{name}: the room did not see the goal\n{log[-2000:]}'
    return f"{name}: APRac2 {joined['options']['world_version']}, {count} locations, {start} starting items, the Protopet has {held}, goal reported"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archipelago', required=True, type=Path)
    parser.add_argument('--client', type=Path, default=Path(__file__).resolve().parents[1] / 'build/room_client.exe')
    args = parser.parse_args()
    args.archipelago, args.client = args.archipelago.resolve(), args.client.resolve()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder, ThreadPoolExecutor(len(ROOMS)) as pool:
        jobs = [pool.submit(play, args, name, options, Path(folder) / name.replace(' ', '-'))
                for name, options in ROOMS.items()]
        for job in jobs:
            print(job.result())


if __name__ == '__main__':
    main()
