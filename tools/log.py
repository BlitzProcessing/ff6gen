import os, sys
verbose = os.environ.get('FF6GEN_VERBOSE') == '1'
if '--verbose' in sys.argv:
    verbose = True
    sys.argv = [a for a in sys.argv if a != '--verbose']
def vprint(*a, **k):
    if verbose:
        print(*a, **k)
