#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Метаданные плагина для Plugin.xml (поле PluginTypeName).
//
// PluginPackager.exe /p ищет в сборке наследника Slb.Ocean.Core.Plugin —
// без него выдаёт "No plug-ins are added" и не создаёт .pip.
// Образец — Slb.Exploration.Gpm.Ocean.PluginEntity из GPM.pip:
//   .class ... extends [Slb.Ocean.Core]Slb.Ocean.Core.Plugin
// -----------------------------------------------------------------------------
using System.Collections.Generic;
using Slb.Ocean.Core;

namespace GrdeclPlugin
{
    public sealed class PluginEntity : Plugin
    {
        public override string Name => "GRDECL print";

        public override string Description =>
            "GRDECL deck to watertight STL for 3D printing";

        public override string Author => "KELs";

        public override string Contact => "KELs";

        public override string PluginUri => "https://github.com/KELs-truepunk/grdecl_to_obj";

        public override string PluginId => "://GrdeclPlugin/GrdeclPlugin/1.0.0";

        public override string ImageResourceName => string.Empty;

        public override string AppVersion => "2018.2";

        public override string Trust => "Default";

        public override IEnumerable<string> Modules => new[]
        {
            typeof(GrdeclModule).AssemblyQualifiedName
        };

        public override IEnumerable<PluginFile> Dependencies => new PluginFile[0];
    }
}
#endif
