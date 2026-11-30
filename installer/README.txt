GRDECL Plugin for Petrel 2018.2
===============================

The installer copies this helper folder to Program Files and registers the
plugin inside Petrel:

  1. GrdeclPlugin.pip is unpacked into
     <Petrel>\Extensions\GrdeclPlugin
  2. the <Plugin> entry is written to
     %APPDATA%\Schlumberger\Petrel\2018\PluginManagerSettings.xml
  3. a duplicate machine-wide entry is removed (if present)

Start Petrel, open an existing project, then use View -> Window -> GRDECL
(or the GRDECL button on the ribbon).

Plugin log: %TEMP%\GrdeclPlugin.log

To uninstall, use "Add or remove programs" or run:
  powershell -ExecutionPolicy Bypass -File uninstall_plugin.ps1

Source and documentation:
  https://github.com/KELs-truepunk/grdecl_to_obj
