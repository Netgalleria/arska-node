#Import("env")
#import os, glob
#pkg_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
#if pkg_dir:
#    lib_srcs = glob.glob(os.path.join(pkg_dir, "libraries", "*", "src"))
#    env.Append(CPPPATH=[p for p in lib_srcs if os.path.isdir(p)])
#json_src = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "ArduinoJson", "src")
#if os.path.isdir(json_src):
#    env.Append(CPPPATH=[json_src])


Import("env")
import os

pkg_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
if pkg_dir:
    libs = ["Network", "WiFi", "FS", "LittleFS", "HTTPClient", "WiFiClientSecure", "SPI"]
    paths = [
        os.path.join(pkg_dir, "libraries", name, "src")
        for name in libs
    ]
    existing = [p for p in paths if os.path.isdir(p)]
    if existing:
        env.Append(CPPPATH=existing)
        net_src = os.path.join(pkg_dir, "libraries", "Network", "src")
        if os.path.isdir(net_src):
            env.Append(BUILD_FLAGS=[f'-I"{net_src}"'])

json_src = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "ArduinoJson", "src")
if os.path.isdir(json_src):
    env.Append(CPPPATH=[json_src])