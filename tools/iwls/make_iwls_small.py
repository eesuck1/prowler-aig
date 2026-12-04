import os

root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
t = open(os.path.join(root, 'main_iwls.c'), encoding='utf-8').read()
assert t.count('#define EE_DECOMPOSE_B0 (8000000)') == 1
t = t.replace('#define EE_DECOMPOSE_B0 (8000000)', '#define EE_DECOMPOSE_B0 (2000000)')
open(os.path.join(root, 'main_iwls_small.c'), 'w', encoding='utf-8').write('#define EE_ROUNDS (2)\n#define EE_FLAT_GENERATIONS (1000000)\n#define EE_PATIENCE (3)\n' + t)
print('ok')
