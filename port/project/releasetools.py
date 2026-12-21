# SPDX-License-Identifier: Apache-2.0
# A file-based KitKat OTA cannot install a dynamic system_a. Keep it as a build
# artifact. Generate the flashable split package from the signed target files.
def FullOTA_Assertions(info):
    info.script.AppendExtra('abort("Use the timelm split package for V60");')
