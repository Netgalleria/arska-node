Import("env")
import os, glob
pkg_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
if pkg_dir:
    lib_srcs = glob.glob(os.path.join(pkg_dir, "libraries", "*", "src"))
    env.Append(CPPPATH=[p for p in lib_srcs if os.path.isdir(p)])
