# Copyright 2026 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

import os
import tempfile
import unittest
import zipfile

from mojom.generate import template_expander
import jinja2


class FakeGenerator:
  """Expands the template it is given, with a filter of its own."""

  def __init__(self, bytecode_path, mark):
    self.bytecode_path = bytecode_path
    self.mark = mark

  def GetTemplatePrefix(self):
    return "fake"

  def GetJinjaParameters(self):
    return {}

  def GetGlobals(self):
    return {"mark": self.mark}

  def GetFilters(self):
    return {"wrap": lambda s: self.mark + s + self.mark, "nest": self.Nest}

  def Nest(self, s):
    # Another environment uses the same template while this one is rendering.
    return FakeGenerator(self.bytecode_path, "-").Expand("inner.tmpl", s)

  def Expand(self, template, x):
    return template_expander.ApplyTemplate(self, template, {"x": x})


class TemplateExpanderTest(unittest.TestCase):

  def _WriteArchive(self, path, bytecode=True):
    env = jinja2.Environment(loader=jinja2.DictLoader({
        "macros.tmpl": "{% macro m(x) %}<{{x|wrap}}>{% endmacro %}",
        "inner.tmpl": "{% from 'macros.tmpl' import m %}{{m(x)}}{{mark}}",
        "outer.tmpl": "{% from 'macros.tmpl' import m %}"
                      "{{m(x)}}{{x|nest}}{{m(x)}}{{mark}}",
    }))
    env.filters.update(FakeGenerator(None, "").GetFilters())
    archive = os.path.join(path, "fake.zip")
    env.compile_templates(archive, extensions=["tmpl"], zip="stored")
    if bytecode:
      template_expander._AddBytecode(archive)
    return archive

  def testEnvironmentsDoNotShareState(self):
    for bytecode in (True, False):
      with self.subTest(bytecode=bytecode), tempfile.TemporaryDirectory() as d:
        self._WriteArchive(d, bytecode)
        self.assertEqual("<+a+><-a->-<+a+>+",
                         FakeGenerator(d, "+").Expand("outer.tmpl", "a"))
        self.assertEqual("<*b*>*",
                         FakeGenerator(d, "*").Expand("inner.tmpl", "b"))

  def testMissingTemplate(self):
    with tempfile.TemporaryDirectory() as d:
      self._WriteArchive(d)
      with self.assertRaises(jinja2.TemplateNotFound):
        FakeGenerator(d, "").Expand("other.tmpl", "")

  def testArchiveIsReproducible(self):
    contents = []
    for _ in range(2):
      with tempfile.TemporaryDirectory() as d:
        with open(self._WriteArchive(d), "rb") as f:
          contents.append(f.read())
        with zipfile.ZipFile(os.path.join(d, "fake.zip")) as archive:
          names = archive.namelist()
          self.assertEqual(6, len(set(names)))
          self.assertEqual({n + "c" for n in names if n.endswith(".py")},
                           {n for n in names if n.endswith(".pyc")})
    self.assertEqual(*contents)


if __name__ == "__main__":
  unittest.main()
