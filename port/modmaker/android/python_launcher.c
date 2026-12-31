/* The Mod Maker on Android: the "python" program. Android starts programs only from the app's own library folder,
 * so this is packed there as libmmpython.so (a program, despite the name) and reached through the link
 * <app files>/Tools/python/python.exe that tool_run.cpp looks for. The converters are started with it exactly as
 * on Windows, and their own subprocess calls with sys.executable come back here.
 * Python itself is libpython3.14.so beside it (python.org's official Android build). */
#include <Python.h>

int main(int argc, char **argv)
{
    return Py_BytesMain(argc, argv);
}
