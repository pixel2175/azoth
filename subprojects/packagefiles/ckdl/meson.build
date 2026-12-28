project('ckdl', 'c', version: '1.0', default_options: ['warning_level=0', 'c_std=gnu11'])

cc = meson.get_compiler('c')
args = ['-DKDL_STATIC_LIB=1', '-DBUILDING_KDL=1']
if cc.has_function('reallocf', prefix: '#include <stdlib.h>')
  args += '-DHAVE_REALLOCF'
endif

inc = include_directories('include')
lib = static_library('kdl',
  'src/bigint.c', 'src/compat.c', 'src/emitter.c', 'src/parser.c',
  'src/str.c', 'src/tokenizer.c', 'src/utf8.c',
  c_args: args,
  include_directories: [inc, include_directories('src')],
  dependencies: cc.find_library('m', required: false))

ckdl_dep = declare_dependency(link_with: lib, include_directories: inc,
  compile_args: '-DKDL_STATIC_LIB=1')
