#!/usr/bin/python3
"""The build tools: what stops a build, and how a guide becomes steps."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import answers  # noqa: E402
import guides  # noqa: E402


class Phrasings(unittest.TestCase):
    def read(self, text, known=("page:a", "using/b#c")):
        with tempfile.NamedTemporaryFile("w", suffix=".txt") as f:
            f.write(text)
            f.flush()
            return answers.phrasings(f.name, known)

    def test_good(self):
        self.assertEqual(self.read("# note\n[page:a]\none\ntwo\n\n[using/b#c]\none\n"),
                         {"page:a": ["one", "two"], "using/b#c": ["one"]})

    def test_missing_empty_unknown_and_twice(self):
        for text in ("[page:a]\none\n", "[page:a]\none\n[using/b#c]\n# later\n",
                     "[page:a]\none\n[using/b#c]\ntwo\n[using/gone]\nthree\n",
                     "[page:a]\none\n[page:a]\ntwo\n[using/b#c]\nthree\n", "lost\n[page:a]\none\n[using/b#c]\ntwo\n"):
            with self.assertRaises(SystemExit):
                self.read(text)


class Steps(unittest.TestCase):
    def test_paragraph_and_five_of_a_list(self):
        text, cut = answers.short("Go to **Files**, see [this](/x/).\n\n- one\n- two\n  - deeper\n- three\n- four\n- five\n- six\n\nMore.")
        self.assertEqual(text, "Go to **Files**, see this.\n\n- one\n- two\n- three\n- four\n- five")
        self.assertTrue(cut)

    def test_whole(self):
        self.assertEqual(answers.short("1. Press <kbd>F1</kbd>.\n2. Wait."), ("1. Press **F1**.\n2. Wait.", False))

    def test_table_and_box(self):
        text, cut = answers.short("| Key | Does |\n| --- | --- |\n| <kbd>A</kbd> | This |")
        self.assertEqual((text, cut), ("- **A**: This", False))
        self.assertEqual(answers.short("> [!CAUTION] Back up first\n> Do.")[0], "**Back up first.** Do.")

    def test_long_paragraph_stops_at_a_sentence(self):
        text, cut = answers.short(" ".join(["This sentence is about forty letters long."] * 20))
        self.assertTrue(cut and text.endswith(".") and len(text) <= answers.PARAGRAPH + 5)


class Pointers(unittest.TestCase):
    known = {"using/look#glow": {}, "using/look": {}}

    def target(self, markdown):
        topic = {"id": "using/bar#glow", "article": "using/bar", "anchor": "glow", "markdown": markdown,
                 "text": answers.english.plain(markdown)}
        return answers.pointer(topic, self.known)

    def test_pointer(self):
        self.assertEqual(self.target("A line of light. It's in **Settings > Themes**. See [Glow](/using/look/#glow)."), "using/look#glow")

    def test_steps_stay(self):
        self.assertEqual(self.target("Choose **Glow** and pick a colour. See [Glow](/using/look/#glow)."), "")
        self.assertEqual(self.target("See [Glow](/using/look/#glow) and [the rest](/using/look/)."), "")


class Markup(unittest.TestCase):
    def clean(self, body):
        return guides.clean("x.md", "using/x", "en", body, {"en": {"using/x": [], "using/y": []}})

    def test_known(self):
        self.assertEqual(self.clean("import { A } from 'b';\n:::note[Hi]\nText <kbd>A</kbd>\n:::\n[y](/using/y/#z) [here](#w)"),
                         "> [!NOTE] Hi\n>\n> Text <kbd>A</kbd>\n[y](help:using/y#z) [here](help:using/x#w)\n")

    def test_unknown_stops_the_build(self):
        for body in ("<Steps>\n1. a\n</Steps>", ":::odd\nx\n:::", "![a](b.png)", "[gone](/using/gone/)", ":::note\nnever closed"):
            with self.assertRaises(SystemExit):
                self.clean(body)


if __name__ == "__main__":
    unittest.main()
