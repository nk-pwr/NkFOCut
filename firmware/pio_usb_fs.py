"""PlatformIO pre-script: add Arduino-ESP32 built-in FS/src include path for USB library.

In Arduino-ESP32 3.3.x, the built-in USB library's USBHostMSC/USBMSCFS includes <FS.h>
without declaring FS in its library manifest. Adding FS/src via PlatformIO's package dir
keeps platformio.ini portable across OSes and framework patch versions.
"""

import os

Import("env")  # type: ignore # noqa: F821

fw_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # type: ignore # noqa: F821
if fw_dir:
    fs_inc = os.path.join(fw_dir, "libraries", "FS", "src")
    if os.path.isdir(fs_inc):
        env.Append(CPPPATH=[fs_inc])  # type: ignore # noqa: F821
