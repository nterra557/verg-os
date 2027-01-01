#!/usr/bin/python3
"""The names of settings collected for the search (tools/page-options.py)."""
import importlib.util
import os
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("page_options", os.path.join(HERE, "../tools/page-options.py"))
page_options = importlib.util.module_from_spec(spec)
spec.loader.exec_module(page_options)


class PageOptions(unittest.TestCase):
    def test_real_pages(self):
        found = page_options.options(os.path.join(HERE, "../qml"))
        self.assertGreater(len(found), 60)
        self.assertIn("Show the input indicator", found["taskbar"]["names"])
        self.assertEqual(found["taskbar"]["context"], "TaskbarPage")
        for page in found.values():
            self.assertFalse([n for n in page["names"] if "%" in n])


if __name__ == "__main__":
    unittest.main()
