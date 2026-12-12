# Script PlatformIO (extra_scripts = pre:../tools/fw_version.py) : inscrit la version du firmware.
# La CI exporte FW_VERSION (date + commit), la même valeur que celle du manifest publié sur le site :
# la carte sait ainsi si elle est à jour. Sans FW_VERSION (compilation locale), la version vaut « dev ».
import os

Import("env")  # noqa: F821 (fourni par PlatformIO)
version = os.environ.get("FW_VERSION", "").strip()
if version:
    env.Append(CPPDEFINES=[("BC_FW_VERSION", env.StringifyMacro(version))])  # noqa: F821
    print("Version du firmware : " + version)
