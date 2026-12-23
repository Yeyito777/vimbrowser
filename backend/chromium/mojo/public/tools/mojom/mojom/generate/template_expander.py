# Copyright 2013 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

# Based on third_party/WebKit/Source/build/scripts/template_expander.py.

import functools
import importlib.util
import marshal
import os.path
import sys
import zipfile
import zipimport

from mojom import fileutil

fileutil.AddLocalRepoThirdPartyDirToModulePath()
import jinja2


class _PrecompiledLoader(jinja2.BaseLoader):
  """Loads templates from the archives that PrecompileTemplates() writes.

  Unlike jinja2.ModuleLoader, this can serve many environments: it reads each
  template's code once and runs it in a new namespace for every environment.
  """
  has_source_access = False

  def __init__(self, path):
    self._archive = zipimport.zipimporter(path)
    self._code = {}

  def load(self, environment, name, globals=None):
    if name not in self._code:
      key = jinja2.ModuleLoader.get_template_key(name)
      try:
        self._code[name] = self._archive.get_code(key)
      except zipimport.ZipImportError as e:
        raise jinja2.TemplateNotFound(name) from e
    namespace = {"__file__": self._code[name].co_filename}
    exec(self._code[name], namespace)
    return environment.template_class.from_module_dict(
        environment, namespace, {} if globals is None else globals)


@functools.lru_cache(maxsize=None)
def _GetPrecompiledLoader(path):
  return _PrecompiledLoader(path)


def ApplyTemplate(mojo_generator, path_to_template, params, **kwargs):
  loader = _GetPrecompiledLoader(
      os.path.join(mojo_generator.bytecode_path,
                   "%s.zip" % mojo_generator.GetTemplatePrefix()))
  final_kwargs = dict(mojo_generator.GetJinjaParameters())
  final_kwargs.update(kwargs)

  jinja_env = jinja2.Environment(
      loader=loader, keep_trailing_newline=True, **final_kwargs)
  jinja_env.globals.update(mojo_generator.GetGlobals())
  jinja_env.filters.update(mojo_generator.GetFilters())
  template = jinja_env.get_template(path_to_template)
  return template.render(params)


def UseJinja(path_to_template, **kwargs):
  def RealDecorator(generator):
    def GeneratorInternal(*args, **kwargs2):
      parameters = generator(*args, **kwargs2)
      return ApplyTemplate(args[0], path_to_template, parameters, **kwargs)

    GeneratorInternal.__name__ = generator.__name__
    return GeneratorInternal

  return RealDecorator


def ApplyImportedTemplate(mojo_generator, path_to_template, filename, params,
                          **kwargs):
  loader = jinja2.FileSystemLoader(searchpath=path_to_template)
  final_kwargs = dict(mojo_generator.GetJinjaParameters())
  final_kwargs.update(kwargs)

  jinja_env = jinja2.Environment(
      loader=loader, keep_trailing_newline=True, **final_kwargs)
  jinja_env.globals.update(mojo_generator.GetGlobals())
  jinja_env.filters.update(mojo_generator.GetFilters())
  template = jinja_env.get_template(filename)
  return template.render(params)


def UseJinjaForImportedTemplate(func):
  def wrapper(*args, **kwargs):
    parameters = func(*args, **kwargs)
    path_to_template = args[1]
    filename = args[2]
    return ApplyImportedTemplate(args[0], path_to_template, filename,
                                 parameters)

  wrapper.__name__ = func.__name__
  return wrapper


def _AddBytecode(path):
  """Adds a .pyc for each Python file in an archive. zipimport prefers those,
  and falls back to the source for another version of Python."""
  with zipfile.ZipFile(path, "a") as archive:
    for source_info in list(archive.infolist()):
      source = archive.read(source_info)
      code = compile(source, source_info.filename, "exec", dont_inherit=True)
      info = zipfile.ZipInfo(source_info.filename + "c", source_info.date_time)
      info.external_attr = source_info.external_attr
      info.create_system = source_info.create_system
      # An unchecked hash-based .pyc has no timestamp, so it is reproducible.
      archive.writestr(
          info,
          importlib.util.MAGIC_NUMBER + (1).to_bytes(4, "little") +
          importlib.util.source_hash(source) + marshal.dumps(code))


def PrecompileTemplates(generator_modules, output_dir):
  for module in generator_modules.values():
    generator = module.Generator(None)
    jinja_env = jinja2.Environment(
        loader=jinja2.FileSystemLoader([
            os.path.join(
                os.path.dirname(module.__file__), generator.GetTemplatePrefix())
        ]))
    jinja_env.filters.update(generator.GetFilters())
    path = os.path.join(output_dir, "%s.zip" % generator.GetTemplatePrefix())
    jinja_env.compile_templates(path,
                                extensions=["tmpl"],
                                zip="stored",
                                ignore_errors=False)
    _AddBytecode(path)
