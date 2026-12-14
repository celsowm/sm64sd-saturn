"""Tests for the native note-sequencer converter (tools/convert_note_seq.py)."""
from __future__ import annotations

import os
import tempfile
import unittest
import wave
from pathlib import Path

from tools.sm64ds_pipeline.filesystem import Filesystem
from tools.sm64ds_pipeline.sdat import SdatArchive, _collect_sseq_events
from tools.convert_note_seq import TICKS_PER_SEC, convert

ROM_ENV = os.environ.get("SM64DS_ROM")


@unittest.skipUnless(ROM_ENV and Path(ROM_ENV).is_file(), "SM64DS_ROM not set")
class TestNoteSeqWithRom(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fs = Filesystem.from_file(Path(ROM_ENV))
        cls.sdat = SdatArchive(cls.fs.read("data/sound_data.sdat"))

    def test_chijou_loop_point(self):
        sseq, _bank, _vol, _wars, _sbnk = self.sdat.read_seq_info(
            self.sdat.seq_by_name["NCS_BGM_CHIJOU"])
        loop_info: dict = {}
        _collect_sseq_events(sseq, max_seconds=90.0, loop_info=loop_info)
        self.assertIn("loop_start_sec", loop_info)
        self.assertGreater(loop_info["loop_start_sec"], 0.0)
        self.assertAlmostEqual(loop_info["loop_end_sec"] - loop_info["loop_start_sec"],
                               68.0, delta=2.0)

    def test_convert_chijou_score_and_bank(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = convert(Path(ROM_ENV), "NCS_BGM_CHIJOU", Path(tmp))
            self.assertGreater(report["notes_emitted"], 1000)
            self.assertEqual(report["notes_skipped_pitch"], 0)
            self.assertLessEqual(report["max_polyphony_gate"], 16)
            self.assertLess(report["bank_pcm8_bytes"], 150_000)
            self.assertEqual(report["loop_ticks"],
                             int(round(report["loop_seconds"] * TICKS_PER_SEC)))
            self.assertTrue((Path(tmp) / "note_seq_data.c").is_file())
            self.assertTrue((Path(tmp) / "note_seq_data.h").is_file())
            with wave.open(str(Path(tmp) / "oracle.wav")) as w:
                self.assertEqual(w.getnchannels(), 2)
                self.assertGreater(w.getnframes(), 1_000_000)

    def test_prepare_stage_music_disc(self):
        from tools.prepare_stage_music import prepare

        with tempfile.TemporaryDirectory() as tmp:
            report = prepare(Path(ROM_ENV), Path(tmp))
            music = (Path(tmp) / "MUSIC.BIN").read_bytes()
            self.assertEqual(len(music), report["file_bytes"])
            self.assertEqual(len(report["tracks"]), 8)
            packed = sum(t["bank_pcm8_bytes"] + t["score_bytes"]
                         for t in report["tracks"])
            self.assertEqual(packed, len(music))
            for track in report["tracks"]:
                self.assertEqual(track["score_bytes"] % 16, 0)
                self.assertLessEqual(track["max_sample_bytes"], 32768)
            self.assertEqual(report["keys"]["castle_grounds"], "grounds")
            self.assertTrue((Path(tmp) / "stage_music_meta.h").is_file())
            self.assertTrue((Path(tmp) / "oracle_grounds.wav").is_file())

    def test_prepare_stage_sfx_disc(self):
        from tools.prepare_stage_sfx import BUDGET_BYTES, SOUNDS, prepare

        with tempfile.TemporaryDirectory() as tmp:
            report = prepare(Path(ROM_ENV), Path(tmp))
            sfx = (Path(tmp) / "SFX.BIN").read_bytes()
            self.assertEqual(len(sfx), report["bank_bytes"])
            self.assertLessEqual(len(sfx), BUDGET_BYTES)
            self.assertEqual(len(report["sounds"]), len(SOUNDS))
            packed = sum(e["samples"] for e in report["bank_entries"])
            self.assertEqual(packed, len(sfx))
            self.assertTrue((Path(tmp) / "stage_sfx_meta.h").is_file())
            # Audition sheet covers the candidate wars for re-mapping.
            self.assertTrue((Path(tmp) / "audition" / "INDEX.txt").is_file())


if __name__ == "__main__":
    unittest.main()
