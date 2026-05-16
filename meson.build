project('hydrahazard', 'c', 'cpp',
  version : '1.1.0',
  default_options : ['c_std=c99', 'cpp_std=c++11', 'optimization=2'])

inc = include_directories('libhydrahazardfmt/include')

libhydrahazardfmt_sources = [
  'libhydrahazardfmt/src/compression/lzx.c',
  'libhydrahazardfmt/src/compression/lfs.c',
  'libhydrahazardfmt/src/compression/yz2.c',
  'libhydrahazardfmt/src/compression/yz2.cpp',
  'libhydrahazardfmt/src/compression/yz2_decoder.c',
  'libhydrahazardfmt/src/archive/pack.c',
  'libhydrahazardfmt/src/archive/udas.c',
]

libhydrahazardfmt = static_library('hydrahazardfmt',
  libhydrahazardfmt_sources,
  include_directories : inc,
  install : true
)

libhydrahazardfmt_dep = declare_dependency(
  include_directories : inc,
  link_with : libhydrahazardfmt
)

executable('lfsx', 'tools/lfs/lfsx.c', dependencies : libhydrahazardfmt_dep)
executable('yz2cli', 'tools/yz2/yz2cli.c', dependencies : libhydrahazardfmt_dep)
executable('packcli', 'tools/pack/packcli.c', dependencies : libhydrahazardfmt_dep)
executable('udascli', 'tools/udas/udascli.c', dependencies : libhydrahazardfmt_dep)
