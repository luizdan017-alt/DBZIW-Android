#!/usr/bin/env python3
"""Poe o tocador do Android (native/video/movie_android.inc) no movie_gl.c, no lugar do substituto de PC."""
import sys
p = sys.argv[1]
s = open(p).read()
mark = '#else\n/* ------------------------------------------------------------------------------------------------ PC stand-in */'
if 'movie_android.inc' not in s:
    if s.count(mark) != 1:
        sys.exit('patch_movie: o movie_gl.c nao tem o ponto esperado')
    s = s.replace(mark, '#elif defined(__ANDROID__)\n#include "video/movie_android.inc"\n' + mark)
    open(p, 'w').write(s)
print('movie_gl.c: tocador do Android (MediaCodec)')
