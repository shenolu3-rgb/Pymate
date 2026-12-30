"""Compile the engine with Cython and start it. Run this file in Pydroid 3."""
import os
import shutil
import subprocess
import sys

NAME = "sunfish_nnue_fast"
NET = "net128kb8.sfnn"

source = os.path.dirname(os.path.abspath(__file__))
# Android won't load compiled libraries from shared storage, so build in
# Pydroid's private home folder.
build = os.path.join(os.path.expanduser("~"), "sunfish_build")
os.makedirs(build, exist_ok=True)

for filename in (NAME + ".py", "fastmoves.c", NET):
    path = os.path.join(source, filename)
    if not os.path.exists(path):
        sys.exit("Missing file: " + path)
    shutil.copy(path, os.path.join(build, filename))

with open(os.path.join(build, "setup.py"), "w") as f:
    f.write('''from setuptools import setup, Extension
from Cython.Build import cythonize

engine = cythonize(
    [Extension("{0}", ["{0}.py"], extra_compile_args=["-O3"])],
    compiler_directives={{"language_level": "3"}},
    force=True)
moves = Extension("fastmoves", ["fastmoves.c"], extra_compile_args=["-O3"])
setup(ext_modules=engine + [moves])
'''.format(NAME))

print("Compiling, this can take a few minutes...", flush=True)
result = subprocess.run(
    [sys.executable, "setup.py", "build_ext", "--inplace", "--force"],
    cwd=build)
if result.returncode != 0:
    sys.exit("Build failed. Copy the error messages above and share them.")

os.environ["SF_NET"] = os.path.join(build, NET)
sys.path.insert(0, build)
import sunfish_nnue_fast as engine

compiled = engine.__file__.endswith(".so")
print("\nLoaded:", engine.__file__)
print("Compiled with Cython:", "YES" if compiled else "NO")
print("C move generator:", "YES" if engine.fastmoves else "NO")
engine.menu()
