Import("env")
import os
pkg_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
net_src = os.path.join(pkg_dir, "libraries", "Network", "src")
if os.path.isdir(net_src):
    env.Append(CPPPATH=[net_src])
