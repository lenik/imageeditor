project(
  'imageeditor',
  'cpp',
  version: '0.1',
  default_options: [
    'cpp_std=c++17',
    'warning_level=2',
  ],
)

cpp = meson.get_compiler('cpp')

wx_dep = dependency(
  'wxwidgets',
  version: '>=3.0.0',
  modules: ['core', 'base', 'adv', 'aui'],
)

sources = files(
  'src/App.cpp',
  'src/MainFrame.cpp',
  'src/CanvasPanel.cpp',
  'src/Layer.cpp',
  'src/Document.cpp',
  'src/History.cpp',
  'src/SelectionOps.cpp',
  'src/PixOps.cpp',
)

inc = include_directories('src')

extra_cpp_args = []
if cpp.get_argument_syntax() == 'gcc'
  extra_cpp_args += ['-Wall', '-Wextra', '-Wpedantic']
elif cpp.get_id() == 'msvc'
  extra_cpp_args += ['/W4', '/permissive-']
endif

executable(
  'imageeditor',
  sources,
  include_directories: inc,
  dependencies: wx_dep,
  cpp_args: extra_cpp_args,
)
