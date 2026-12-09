"""Syntax check for the code editor (task 125): compile() only, so nothing is written next to the
script (py_compile would create __pycache__ inside a calculation folder). A SyntaxError leaves the
usual traceback on stderr, which the editor turns into a line marker."""
import sys

path = sys.argv[1]
with open(path, "rb") as source:
    compile(source.read(), path, "exec", dont_inherit=True)
print("OK")
