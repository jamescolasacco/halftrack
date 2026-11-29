import importlib.util
from pathlib import Path
import tempfile
import unittest


tool_path = Path(__file__).resolve().parents[1] / "scripts" / "compare_menu_shortcuts.py"
spec = importlib.util.spec_from_file_location("menu_comparison", tool_path)
menus = importlib.util.module_from_spec(spec)
spec.loader.exec_module(menus)


class MenuCaptureTests(unittest.TestCase):
    def test_key_characters_are_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.tsv"
            path.write_bytes(b"View\tSwitch\t\t\t8\r\nEdit\tApply\t\r\t0\nEdit\tPlay\t \t8\n")
            actual = menus.read_capture([path])
            self.assertEqual(actual, {"View": [("Switch", "\t", 8)],
                                      "Edit": [("Apply", "\r", 0), ("Play", " ", 8)]})
            with self.assertRaisesRegex(ValueError, "captured twice"):
                menus.read_capture([path, path])
            for malformed in [b"", b"Edit\tBroken\t\t0\n", b"Edit\tBroken\tX\t18\n"]:
                path.write_bytes(malformed)
                with self.assertRaises(ValueError):
                    menus.read_capture([path])

    def test_same_key_different_labels_modifiers_order_or_presence(self):
        record = ("Action", "A", 8)
        other = ("Other", "B", 8)
        reference = {"One": [record, other, record]}
        self.assertFalse(menus.compare(reference, reference)["One"]["changes"])
        for candidate in [[other, record, record], [("First", "A", 8), other, record],
                          [("Action", "A", 0), other, record], [record, other], []]:
            with self.subTest(candidate=candidate):
                result = menus.compare(reference, {"One": candidate, "Two": [record]})
                self.assertTrue(result["One"]["changes"])
                self.assertEqual(result["Two"]["reference_count"], 0)
                self.assertEqual(result["Two"]["changes"][0]["candidate"], [record])
