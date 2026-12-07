Import("env")
import os, glob
pkg_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
if pkg_dir:
    lib_srcs = glob.glob(os.path.join(pkg_dir, "libraries", "*", "src"))
    env.Append(CPPPATH=[p for p in lib_srcs if os.path.isdir(p)])
json_src = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "ArduinoJson", "src")
if os.path.isdir(json_src):
    env.Append(CPPPATH=[json_src])
