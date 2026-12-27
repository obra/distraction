"""Desktop tests only. No attached device or camera required."""
import io
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import cv2 as cv
import numpy as np

from glass import BOTTOM, CORNERS, Unusable, follow_marks, register, residuals, score, stripe_components, stripe_line, stripe_text, target
from run import BUILD, Link, Session, review, transport
from motion import contrast_masks, contrasts, motion
from simulate import Pigment, photograph


class Registration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pages = [target(BUILD/'targets', True, i) for i in range(5)]

    def test_readable_landscape_and_portrait(self):
        for gray in (False, True):
            for i in range(5):
                page = target(BUILD/'targets', gray, i)
                image = photograph(page, i, sideways=bool(i%2))
                for frame in (image, cv.rotate(image, cv.ROTATE_180)):
                    registered, quality = register(frame, page)
                    self.assertLess(quality['corner_error'], 1.0)
                    self.assertGreater(quality['match'], .9)
                    self.assertEqual(registered.shape, page.shape)

    def test_only_the_margin_below_the_last_mark_can_be_missing(self):
        page = self.pages[0]
        image = np.uint8(204-120*page)
        _, quality = register(image[:BOTTOM], page, np.eye(3))
        self.assertGreater(quality['match'], .99)
        with self.assertRaises(Unusable):
            register(image[:BOTTOM-12], page, np.eye(3))

    def test_reject_incomplete_or_wrong_input(self):
        raw = photograph(self.pages[0])
        cases = (raw[:, 270:], np.full_like(raw, 150), 120 + raw//10,
                 cv.GaussianBlur(raw, (41, 41), 9), photograph(self.pages[2]))
        for frame in cases:
            with self.assertRaises(Unusable):
                register(frame, self.pages[0])

    def test_rounded_bezel_still_requires_all_marks(self):
        page = self.pages[0]
        clipped = page.copy()
        y, x = np.indices(page.shape)
        clipped[np.minimum(y, 767-y)+np.minimum(x, 551-x)<41] = 1
        image = photograph(clipped)
        result, quality = register(image, page)
        self.assertGreater(quality['match'], .9)
        left, top = CORNERS[0]
        clipped[top:top+64, left:left+64] = 0
        with self.assertRaises(Unusable):
            register(photograph(clipped), page)

    def test_markers_avoid_corner_reflections(self):
        page = self.pages[0]
        bright = page.copy()
        for rows in (slice(0, 64), slice(-64, None)):
            for columns in (slice(0, 64), slice(-64, None)):
                bright[rows, columns] = 0
        _, quality = register(photograph(bright), page)
        self.assertGreater(quality['match'], .9)

    def test_bezel_shadow_only_covers_outward_quiet_zone(self):
        page = self.pages[0]
        image = np.uint8(204-49*page)
        image[:7] = image[-7:] = 155
        _, quality = register(image, page, np.eye(3))
        self.assertAlmostEqual(quality['contrast'], 49, places=3)
        # A wrong cell inside the pattern still invalidates a dim marker.
        x, y = CORNERS[0]
        image[y+8:y+16, x+8:x+16] = 204
        with self.assertRaises(Unusable):
            register(image, page, np.eye(3))

    def test_low_contrast_requires_confident_marker_cells(self):
        page = self.pages[0]
        image = photograph(page)
        low = 130 + image//4
        _, quality = register(low, page)
        self.assertLess(quality['contrast'], 55)
        self.assertGreater(quality['match'], .85)
        with self.assertRaises(Unusable):
            register(130 + image//6, page)

    def test_known_ghosting_and_age(self):
        page, old, older = self.pages[:3]
        def frame(dark, seed):
            return register(photograph(dark, seed), page)[0]
        ref = frame(page, 17)
        control = score(frame(page, 9), ref, old, page)
        self.assertLess(abs(control['black_to_white']), .005)
        values = []
        for amount in (.025, .06, .12):
            held = frame(page + (page == 0)*(amount*old+.03*older), 20)
            values.append(score(held, ref, old, page)['black_to_white'])
        self.assertGreater(values[0], .01)
        self.assertTrue(values[0] < values[1] < values[2])
        recent, earlier = residuals(held, ref, page, [old,older])
        self.assertGreater(recent, 2*earlier)
        self.assertGreater(earlier, .01)
        with self.assertRaises(Unusable):
            residuals(held, ref, page, [old,old])

    def test_all_transition_classes(self):
        old, page = self.pages[3:]
        clean, _ = register(photograph(page, 2), page)
        held, _ = register(photograph(page+.08*(page==0)*old, 4), page)
        m = score(held, clean, old, page)
        self.assertEqual(len([k for k in m if '_to_' in k]), 9)
        self.assertGreater(m['black_to_white'], m['gray_to_white'])
        self.assertGreater(m['gray_to_white'], .02)
        self.assertLess(abs(m['white_to_white']), .004)

    def test_narrow_stripe_line_is_separate_from_bulk_tone(self):
        old, new = self.pages[3:]
        bulk = new + .02*old + .03
        self.assertAlmostEqual(stripe_line(bulk, new, old, new), 0, places=5)
        line = (old[:, :-1] == 0) & (old[:, 1:] > 0) & (old[:, 1:] < .9)
        bulk[:, 1:] += .08*line
        self.assertAlmostEqual(stripe_line(bulk, new, old, new), .04, places=5)

    def test_old_letters_inside_gray_are_distinct_from_vertical_bands(self):
        other, text, absent, vertical, page = self.pages
        held = page + .12*vertical
        self.assertAlmostEqual(stripe_text(held, page, page, text, other), 0, places=5)
        held += .03*text
        self.assertAlmostEqual(stripe_text(held, page, page, text, other), .03, places=5)
        self.assertLess(abs(stripe_text(held, page, page, absent, other)), .005)

    def test_light_stroke_and_dark_edges_in_lower_gray_bands(self):
        page, earlier, _, stripes, gray = self.pages
        ghost = -.027*(page > .9) + .042*((earlier > 0) & (earlier < .9))
        held = gray + .10*stripes + cv.GaussianBlur(ghost, (7, 7), 1.15)
        fit = stripe_components(held, gray, self.pages)
        np.testing.assert_allclose(fit, [-.027, 0, 0, .042, 0], atol=1e-5)
        with self.assertRaises(Unusable):
            stripe_components(held, gray, [page, page, page, stripes, gray])

    def test_stripes_require_a_valid_pose_and_all_markers(self):
        text, stripes = self.pages[0], self.pages[4].copy()
        _, pose = register(photograph(text, 4), text)
        y, x = np.indices(stripes.shape)
        stripes[np.minimum(y, 767-y)+np.minimum(x, 551-x)<41] = 1
        image = photograph(stripes, 4)
        _, quality = register(image, self.pages[4], pose['transform'])
        self.assertGreater(quality['match'], .95)
        with self.assertRaises(Unusable):
            register(np.roll(image, 18, axis=1), self.pages[4], pose['transform'])
        prior = photograph(text, 4)
        shifted = np.roll(image, 22, axis=1)
        aligned = follow_marks(prior, shifted, pose['transform'])
        _, quality = register(shifted, self.pages[4], aligned)
        self.assertGreater(quality['match'], .95)
        with self.assertRaises(Unusable):
            follow_marks(prior, np.roll(image, 42, axis=1), pose['transform'])

    def test_read_time_requires_sustained_ink_and_clearance(self):
        page, old = self.pages[:2]
        masks = contrast_masks(old, page)
        previous, clean = [np.uint8(205-140*p) for p in (old, page)]
        matrix = np.eye(3)
        both = np.minimum(previous, clean)
        frames = [(t, previous if t < 90 else clean if t == 120 or t >= 270 else both)
                  for t in range(-90, 1050, 30)]
        refs = [contrasts(p, matrix, masks) for p in (previous, clean)]
        measured = motion(frames, 0, matrix, masks, *refs)
        self.assertEqual(measured['ink_ms'], 90)
        self.assertEqual(measured['clear_ms'], 270)
        self.assertEqual(measured['read_ms'], 270)
        with self.assertRaises(Unusable):
            motion(frames[:8]+frames[11:], 0, matrix, masks, *refs)

    def test_illustration_cannot_determine_reading_time(self):
        page, old = self.pages[:2]
        masks = contrast_masks(old, page, illustration=True)
        previous, clean = [np.uint8(205-140*p) for p in (old, page)]
        midway = previous.copy()
        midway[150:330] = clean[150:330]
        refs = [contrasts(p, np.eye(3), masks) for p in (previous, clean)]
        frames = [(t, previous if t<90 else midway if t<210 else clean)
                  for t in range(-90, 1050, 30)]
        result = motion(frames, 0, np.eye(3), masks, *refs)
        self.assertEqual(result['illustration_ms'], 90)
        self.assertEqual(result['read_ms'], 210)

    def test_gray_edge_overshoot_delays_stable_reading(self):
        page, old = self.pages[:2]
        masks = contrast_masks(old, page, illustration=True)
        previous, clean = [np.uint8(205-140*p) for p in (old, page)]
        bold = clean.copy()
        bold[350:660][page[350:660] > 0] = 65
        refs = [contrasts(p, np.eye(3), masks) for p in (previous, clean)]
        frames = [(t, previous if t<90 else bold if t<510 else clean)
                  for t in range(-90, 1050, 30)]
        result = motion(frames, 0, np.eye(3), masks, *refs)
        self.assertEqual(result['read_ms'], 90)
        self.assertEqual(result['stable_ms'], 510)
        self.assertGreater(result['weight_change'], .1)
        self.assertAlmostEqual(result['final_core'], 1, places=3)

    def test_static_marks_detect_camera_gain_step(self):
        page, old = self.pages[:2]
        masks = contrast_masks(old, page)
        previous, clean = [np.uint8(200-140*p) for p in (old, page)]
        matrix = np.eye(3)
        refs = [contrasts(p, matrix, masks) for p in (previous, clean)]
        frames = [(t, previous if t<120 else 40+clean//2 if t<510 else clean)
                  for t in range(-90, 1050, 30)]
        result = motion(frames, 0, matrix, masks, *refs)
        self.assertEqual(result['read_ms'], 510)
        self.assertEqual(result['calibrated_ms'], 120)
        self.assertAlmostEqual(min(result['marker_gain']), .5, delta=.01)

    def test_interruption_history(self):
        panel = Pigment()
        old, page = self.pages[3:]
        panel.preview(old, True, 8)
        panel.preview(page, True, 8)
        cleared = (old > .9) & (page == 0)
        self.assertTrue(np.all(panel.owed[cleared] == 16))
        self.assertTrue(np.all(panel.direction[cleared] == -1))
        panel.preview(old, True, 8)
        self.assertTrue(np.all(panel.owed[cleared] == 0))
        self.assertTrue(np.all(panel.direction[cleared] == 1))
        self.assertTrue(np.all(panel.confidence[cleared] < .95))
        panel.finish(True, 8)
        self.assertFalse(panel.owed.any())


class Protocol(unittest.TestCase):
    def test_idle_at_usb_packet_boundary(self):
        # On the A4 a full USB packet can remain buffered until the next
        # short packet. Never repeat a command to retrieve its reply.
        idle = b'LAB 21 ok page=3 drives=10 pending=0 ms=751 hit=0 power_ms=500\r\n'
        self.assertEqual(len(idle), 64)
        for counter in (22, 1):
            read, write = os.pipe()
            with os.fdopen(read, 'rb') as stream, os.fdopen(write, 'wb', buffering=0) as device:
                class Console:
                    def write(self, packet):
                        for line in packet.splitlines():
                            if line == b'lab 0 status':
                                device.write(self.pending + f'LAB 0 ready version=simulator next={self.next}\r\n'.encode())
                                self.pending = b''
                            elif line == b'lab 21 idle' and self.next == 21:
                                self.pending, self.next = idle, counter
                            else:
                                raise AssertionError(line)
                        return len(packet)

                    def flush(self):
                        if self.pending:
                            device.close()

                console = Console()
                console.pending, console.next = b'', 21
                link = Link((stream, console), 'simulator', lambda **event: None)
                if counter == 22:
                    self.assertEqual(link.send('idle', 3)['drives'], '10')
                    self.assertEqual(link.seq, 22)
                else:
                    with self.assertRaises(RuntimeError):
                        link.send('idle', 3)
                    self.assertFalse(link.connected)

    def test_settled_stripes_use_a_cleared_source(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 2, 1)
            session.measure(pattern=True, settled=True)
            session.link.send('finish')
            events = list(map(json.loads, (Path(out)/'events.jsonl').read_text().splitlines()))
            result = next(e for e in events if e['type']=='measurement')
            self.assertEqual(result['source'], 'cleared')
            self.assertEqual(result['edges'], [3, 2, 2, 1])
            turn = next(e for e in events if e.get('command')=='turn 4')
            self.assertEqual(int(turn['drives']), 2)
            self.assertEqual(int(turn['pending']), 1)

    def test_gray_round_trip_waits_for_correction_without_clearing(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 0, 1, 8, 0, [1, 3, 1, 8])
            session.measure(pattern=True, round_trip=True)
            session.link.send('finish')
            events = list(map(json.loads, (Path(out)/'events.jsonl').read_text().splitlines()))
            result = next(e for e in events if e['type']=='measurement')
            self.assertEqual(result['source'], 'refined')
            drives = [e for e in events if e['type']=='ack' and e.get('page')=='3']
            self.assertEqual([e['command'] for e in drives], ['turn 3', 'idle'])
            self.assertEqual([e['pending'] for e in drives], ['1', '0'])
            turn = next(e for e in events if e.get('command')=='turn 4')
            self.assertEqual(int(turn['drives']), 3)

    def test_eight_stripe_turns_share_one_clean_chart(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 0, 1, 8, 0, (1, 4, 2, 5))
            session.stripe_cycle()
            session.link.send('finish')
            events = list(map(json.loads, (Path(out)/'events.jsonl').read_text().splitlines()))
            turns = [e for e in events if e['type']=='ack' and e.get('command','').startswith('turn ')]
            self.assertEqual([e['page'] for e in turns], ['3', '4']*4)
            self.assertTrue(all(e['pending']=='1' for e in turns))
            self.assertEqual([e['hit'] for e in turns[1::2]], ['1','0','0','1'])
            self.assertEqual(events[-1]['drives'], '9')
            self.assertEqual([e['source'] for e in events if e['type']=='measurement'],
                             ['refined','rapid','rapid','refined'])

    def test_timed_staging_with_simulated_camera(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 20, 80)
            new, old = [photograph(p, 8) for p in session.pages[:2]]
            sent = {}
            def record(**event):
                if event['type']=='ack':
                    sent[event['command']] = session.link.sent
                session.log(**event)
            session.link.log = record
            def snapshots():
                yield [(0, old)]*5
                yield [(0, old)]*5
                start = sent['turn 0']
                yield [(start+t, np.roll(old if t<180 else new, min(6, t//30), axis=1))
                       for t in range(-90, 1050, 30)]
                yield [(0, np.roll(new, 6, axis=1))]*5
                yield [(0, new)]*5
            session.frames = snapshots().__next__
            session.timed('staged')
            session.link.send('finish')
            records = [json.loads(s) for s in (Path(out)/'events.jsonl').read_text().splitlines()]
            result = next(e for e in records if e['type']=='optical')
            self.assertEqual(result['read_ms'], 180)
            self.assertGreater(result['shift'], 5)
            self.assertLess(result['tracking_error'], .5)
            self.assertLess(abs(result['black_to_white']), .005)

    def test_ninth_settled_turn_uses_no_intermediate_clear(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 4)
            new, old = [photograph(p, 8) for p in session.pages[:2]]
            sent = {}
            def record(**event):
                if event.get('command')=='turn 0':
                    sent['turn'] = session.link.sent
                session.log(**event)
            session.link.log = record
            def snapshots():
                yield [(0, old)]*5
                yield [(0, old)]*5
                yield [(0, old)]*5
                start = sent['turn']
                yield [(start+t, old if t<150 else new) for t in range(-90, 1050, 30)]
                yield [(0, new)]*5
                yield [(0, new)]*5
            session.frames = snapshots().__next__
            session.timed('series-wake')
            session.link.send('finish')
            records = [json.loads(s) for s in (Path(out)/'events.jsonl').read_text().splitlines()]
            turns = [e for e in records if e['type']=='ack' and e['command'].startswith('turn ')]
            self.assertEqual([int(t['page']) for t in turns], [2, 1]*4+[0])
            self.assertEqual(int(turns[-1]['drives']), 11)
            self.assertEqual(turns[-1]['hit'], '1')
            timing = next(e for e in records if e['type']=='optical')
            self.assertEqual(timing['read_ms'], 150)
            self.assertEqual(len(timing['prior_turns']), 8)
            self.assertTrue(all(t['pending']=='1' for t in timing['prior_turns']))

    def test_alternating_turns_keep_the_cleared_reference(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 0, 1, 12, 1, (1, 2, 1, 8))
            new, old = [photograph(p, 8) for p in session.pages[:2]]
            def snapshots():
                yield [(0, old)]*5
                yield [(0, new)]*5
                for _ in range(4):
                    yield [(0, old)]*5
                    yield [(0, old)]*5
                    start = turn['sent']
                    yield [(start+t, old if t<90 else new) for t in range(-90, 1050, 30)]
                    yield [(0, new)]*5
            turn = {}
            def record(**event):
                if event.get('command')=='turn 0':
                    turn['sent'] = session.link.sent
                session.log(**event)
            session.link.log = record
            session.frames = snapshots().__next__
            session.cycle('cycle-wake')
            session.link.send('finish')
            records = [json.loads(s) for s in (Path(out)/'events.jsonl').read_text().splitlines()]
            turns = [e for e in records if e['type']=='ack' and e['command'].startswith('turn ')]
            self.assertEqual([int(t['page']) for t in turns], [1, 0]*4)
            self.assertEqual([t['hit'] for t in turns], ['0', '1']*4)
            results = [e for e in records if e['type']=='optical']
            self.assertEqual([r['pair'] for r in results], [1, 2, 3, 4])
            for r in results:
                self.assertAlmostEqual(r['source_contrast'], 1, places=2)
                self.assertAlmostEqual(r['read_ms'], 90, delta=1)

    def test_depth_changes_without_a_clear(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 0, 80)
            clean = session.reference(0)
            new, old, _, _, chart = [photograph(p, 8) for p in session.pages]
            def snapshots():
                yield [(0, old)]*5
                yield [(0, chart)]*5
                for staged in (False, True):
                    yield [(0, old)]*5
                    if staged:
                        yield [(0, old)]*5
                    start = session.link.sent
                    yield [(start+t, old if t<90 else new) for t in range(-90, 1050, 30)]
                    yield [(0, new)]*5
                yield [(0, chart)]*5
                yield [(0, chart)]*5
            session.frames = snapshots().__next__
            session.depth_cycle(clean, [('text', 0, 0, 0), ('source', 8, 24, 0, 0, 4, 5),
                                        ('text', 18, 24, 2, 3, 0, 1),
                                        ('refined', 18, 24, 4, 2, 4, 4), ('rapid', 8, 24, 4, 0, 4, 5)])
            session.link.send('finish')
            records = [json.loads(s) for s in (Path(out)/'events.jsonl').read_text().splitlines()]
            acks = [e for e in records if e['type']=='ack']
            first = next(i for i,e in enumerate(acks) if e['command']=='turn 0')
            self.assertFalse(any(e['command'].startswith('reference') for e in acks[first:]))
            turns = [e for e in acks[first:] if e['command'].startswith('turn ')]
            self.assertEqual([int(t['page']) for t in turns], [0, 1, 0, 1, 0, 3, 4, 3, 4])
            self.assertEqual([int(t['hit']) for t in turns], [0, 0, 0, 0, 1, 0, 1, 0, 0])
            self.assertEqual([e['edges'] for e in records if e['type']=='optical'], [[], [18, 24, 2, 3, 0, 1]])
            self.assertEqual([e['source_edges'] for e in records if e['type']=='optical'],
                             [[], [8, 24, 0, 0, 4, 5]])
            self.assertEqual([e['source'] for e in records if e['type']=='measurement'], ['refined', 'rapid'])

    def test_visible_precharge_is_excluded(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            options = argparse.Namespace(port=None, camera=None, version='simulator')
            session = Session(streams, options, Path(out))
            session.profile(1, 18, 80, 3, 2, 4)
            new, old = session.pages[:2]
            leaked = old + .14*new*(old == 0)
            session.frames = iter([[(0, photograph(p, 3))]*5 for p in (old, leaked)]).__next__
            with self.assertRaisesRegex(Unusable, "Unstable image"):
                session.timed('probe1')
            session.link.send('finish')
            events = [json.loads(line) for line in (Path(out)/'events.jsonl').read_text().splitlines()]
            self.assertFalse(any(e['type']=='optical' for e in events))
            stage = next(e for e in events if e['type']=='staged')
            self.assertGreater(stage['black_to_white'], .01)

    def test_preparation_is_bounded(self):
        with transport(None) as streams:
            link = Link(streams, 'simulator', lambda **kw: None)
            for early in range(3):
                link.send('waveform 1 18 80', -1)
                link.send('edges 3 2', -1)
                link.send('trim 4', -1)
                before = link.send('reference 1', 1)
                loaded = link.send('probe 0 '+str(early), 1)
                self.assertEqual(int(loaded['drives']), int(before['drives'])+bool(early))
                link.send('idle', 1)
                self.assertEqual(link.send('wake', 1)['drives'], loaded['drives'])
                self.assertEqual(link.send('turn 0', 0)['hit'], '1')
            link.send('finish')

    def test_prefetch_never_turns_the_page(self):
        with transport(None) as streams:
            link = Link(streams, 'simulator', lambda **kw: None)
            for first in (0, 8, 17, 18, 20, 24):
                link.send(f'waveform 1 {first} 80', -1)
                if first==18:
                    link.send('edges 3 1', -1)
                baseline = link.send('reference 1', 1)
                staged = link.send('stage 0', 1)
                self.assertEqual(baseline['drives'], staged['drives'])
                link.send('idle', 1)
                self.assertEqual(link.send('turn 0', 0)['hit'], '1')
                link.send('idle', 0)
                link.send('stage 1', 0)
                self.assertEqual(link.send('turn 2', 2)['hit'], '0')
            link.send('finish')

    def test_review_holds_the_result_before_each_clear(self):
        with transport(None) as streams:
            replies = []
            link = Link(streams, 'simulator', lambda **event: replies.append(event))
            screens = []
            def inspect(label):
                screens.append((label, replies[-1]['page'], replies[-1]['pending']))
            review(link, inspect)
            link.send('finish')
            self.assertEqual([page for _, page, _ in screens], ['4','4','4','0','0','0'])
            self.assertTrue(all(pending=='0' for _, _, pending in screens))
            self.assertTrue(any(event.get('hit')=='1' for event in replies))

    def test_real_desktop_commands(self):
        with patch('run.still', side_effect=AssertionError), transport(None) as streams:
            link = Link(streams, 'simulator', lambda **kw: None)
            link.send('waveform 1 8 80', -1)
            link.send('reference 0', 0)
            burst = link.send('burst 2 1 8 40', 1)
            self.assertEqual(int(burst['drives']), 9)
            self.assertEqual(int(link.send('turn 0')['pending']), 1)
            link.send('idle', 0)
            self.assertEqual(int(link.send('turn 1')['pending']), 0)
            link.send('finish')

    def test_drifting_frames_cannot_blur_a_reference(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            session = Session(streams, argparse.Namespace(port='test', camera=None, version='simulator'), Path(out))
            session.profile(1, 0, 80)
            normal = photograph(session.pages[0], 3)
            moving = [(i, np.roll(normal, i, axis=1)) for i in range(5)]
            session.frames = iter([moving, [(0, normal)]*5]).__next__
            with patch('run.time.sleep'):
                session.reference(0)
            session.link.send('finish')
            np.testing.assert_array_equal(session.frame, normal)
            self.assertEqual(session.index, 2)

    def test_reframing_retries_only_the_stationary_image(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            session = Session(streams, argparse.Namespace(port='test', camera=None, version='simulator'), Path(out))
            session.profile(1, 0, 80)
            normal = photograph(session.pages[0], 3)
            session.frames = iter([[(0, image)]*5 for image in (normal//8, normal)]).__next__
            with patch('run.time.sleep'):
                session.reference(0)
            session.link.send('finish')
            events = [json.loads(line) for line in (Path(out)/'events.jsonl').read_text().splitlines()]
            self.assertEqual(sum(e['type']=='unstable' for e in events), 1)
            self.assertEqual(sum(e.get('command')=='reference 0' for e in events), 1)
            self.assertEqual(events[-1]['drives'], '1')

    def test_calibration_excludes_clipped_and_dim_samples(self):
        with tempfile.TemporaryDirectory() as out, transport(None) as streams:
            session = Session(streams, argparse.Namespace(port=None, camera=None, version='simulator'), Path(out))
            normal = photograph(target(BUILD/'targets', 1, 0), 3)
            dark = normal//8
            blown = np.minimum(normal.astype(int)+80, 255).astype(np.uint8)
            session.frames = iter([[(0, image)]*5 for image in (dark, normal, blown, normal, normal)]).__next__
            with patch('run.time.sleep'):
                session.align((0, 25, 50))
            session.link.send('finish')
            events = [json.loads(line) for line in (Path(out)/'events.jsonl').read_text().splitlines()]
            self.assertEqual([e['level'] for e in events if e['type']=='lamp'], [25])
            self.assertEqual([e['level'] for e in events if e['type']=='illumination'], [0, 50])
            self.assertEqual(events[-1]['drives'], '1')

    def test_lamp_preserves_the_reference(self):
        with transport(None) as streams:
            link = Link(streams, 'simulator', lambda **event: None)
            link.send('waveform 1 0 80', -1)
            link.send('reference 0', 0)
            for value in (0, 40, 80):
                reply = link.send(f'light {value}', 0)
                self.assertEqual(reply['drives'], '1')
            link.send('finish')

    def test_prediction_chooses_drive_without_displaying_the_future(self):
        with transport(None) as streams:
            link = Link(streams, 'simulator', lambda **event: None)
            link.send('waveform 1 18 80', -1)
            link.send('edges 3 2', -1)
            link.send('reference 0', 0)
            for _ in range(6):
                link.send('depth 0 8 12', 0)
                link.send('turn 1', 1)
                link.send('idle', 1)
                link.send('depth 1 8 12', 1)
                before = link.send('stage 0', 1)
                after = link.send('turn 0', 0)
                self.assertEqual(after['hit'], '1')
                self.assertEqual(int(after['drives']), int(before['drives'])+1)
                self.assertEqual(after['pending'], '1')
                link.send('idle', 0)
            self.assertEqual(int(link.send('finish')['drives']), 13)

    def test_reader_trials_keep_one_reference_and_use_staged_returns(self):
        with transport(None) as streams:
            link = Link(streams, 'simulator', lambda **event: None)
            link.send('waveform 1 18 80', -1)
            link.send('reference 0', 0)
            for mode in [1, 4, 5, 6, 1, 6]:
                link.send(f'reader {mode}', 0)
                link.send('turn 1', 1)
                link.send('idle', 1)
                link.send('stage 0', 1)
                turn = link.send('turn 0', 0)
                self.assertEqual((turn['hit'], turn['pending']), ('1', '1'))
                link.send('idle', 0)
            self.assertEqual(link.send('finish')['drives'], '13')

    def test_fails_closed(self):
        def run(lines):
            return subprocess.run([BUILD/'a4-optics'], input=lines, text=True,
                                  capture_output=True, check=True, timeout=5).stdout
        setup = 'lab 1 waveform 1 8 80\nlab 2 reference 0\n'
        gray = 'lab 1 waveform 1 18 80\n'
        ready = gray+'lab 2 edges 3 2\nlab 3 reference 1\n'
        ink = gray+'lab 2 edges 3 2\nlab 3 solid '
        balance = gray+'lab 2 edges 3 2\nlab 3 balance '
        depth = ready+'lab 4 depth '
        for invalid in (depth+'0 18 24 0 0 1', depth+'0 18 24 1 0 6', depth+'0 18 24 0 0 5',
                        depth+'0 18 24 2 0 2', depth+'0 8 24 1 0 3',
                        depth+'0 18 24 2 0 3\nlab 5 turn 0\nlab 6 depth 1 18 24 2 0 1',
                        depth+'5 8 12', depth+'0 5 12', depth+'0 8 7', depth+'0 8 19',
                        depth+'0 18 24 5 0', depth+'0 6 24 1 0', depth+'0 8 24 0 9',
                        depth+'0 8 21 0 2', depth+'0 18 24 1',
                        depth+'0 8 12\nlab 5 stage 0\nlab 6 depth 1 8 14',
                        balance+'5 2 0 0', balance+'0 5 0 0', balance+'1 1 5 0', balance+'1 1 0 17',
                        gray+'lab 2 balance 1 1 1 0', ready+'lab 4 balance 1 1 1 0',
                        'lab 1 light 81', setup+'lab 3 turn 1\nlab 4 light 40',
                        ink+'7 0', ink+'18 1', ink+'12 2', ink+'256 0',
                        ink+'12 0\nlab 4 trim 1', ink+'12 0\nlab 4 reference 1\nlab 5 probe 0 1',
                        gray+'lab 2 edges 3 2\nlab 3 trim 2\nlab 4 solid 12 0',
                        gray+'lab 2 border 1', gray+'lab 2 edges 3 2\nlab 3 border 3',
                        gray+'lab 2 trim 1', gray+'lab 2 edges 3 2\nlab 3 trim 9',
                        ready+'lab 4 reader 4 0 0 8 8', ready+'lab 4 reader 4 9 0 8 8',
                        ready+'lab 4 reader 4 6 2 8 5 9',
                        ready+'lab 4 reader 6 3 1 8 8', ready+'lab 4 reader 5 4 1 17 0',
                        ready+'lab 4 reader 7', ready+'lab 4 stage 0\nlab 5 reader 4',
                        ready+'lab 4 probe 0 3', ready+'lab 4 wake',
                        ready+'lab 4 probe 0 1\nlab 5 turn 2',
                        ready+'lab 4 stage 0\nlab 5 wake\nlab 6 wake',
                        'lab 1 stage 1', setup+'lab 3 stage 0',
                        gray+'lab 2 edges 4 3', gray+'lab 2 edges 5 0',
                        setup+'lab 3 edges 4 1', gray+'lab 2 reference 0\nlab 3 edges 3 2',
                        setup+'lab 3 turn 1\nlab 4 stage 2',
                        'lab 1 waveform 1 19 80', 'lab 1 waveform 0 14 80',
                        'lab 1 waveform 1 12 1000', 'lab 1 turn 0', 'lab 1 idle junk',
                        'lab 2 finish', 'lab 1 waveform 1 12 80\nlab 1 reference 1',
                        'lab 1 waveform 0 6 80\nlab 2 reference 99', 'x'*70):
            self.assertIn('LAB aborted', run(invalid+'\n'))
        self.assertNotIn('ok page=', run('lab 1 reference'))

    def test_disconnect_and_wrong_build(self):
        for reply, exception in [(b'', RuntimeError),
                                 (b'LAB 0 ready version=other next=1\n', RuntimeError)]:
            read, write = os.pipe()
            os.write(write, reply)
            os.close(write)
            with os.fdopen(read, 'rb') as stream, self.assertRaises(exception):
                Link((stream, io.BytesIO()), 'simulator', lambda **kw: None)


if __name__=='__main__':
    unittest.main()
