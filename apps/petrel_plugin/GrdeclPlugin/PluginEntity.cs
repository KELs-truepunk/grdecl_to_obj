#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Метаданные плагина для Plugin.xml (поле PluginTypeName).
//
// PluginPackager.exe /p ищет в сборке наследника Slb.Ocean.Core.Plugin —
// без него выдаёт "No plug-ins are added" и не создаёт .pip.
//
// Сигнатуры сверены по IL Slb.Ocean.Core.dll (Petrel 2018.2):
//   PluginIdentifier   .ctor(string id, Version version)
//   ModuleReference    .ctor(Type moduleType)
//   ModuleTrust        .ctor(string name)  // "Default"
//   Plugin.PluginUri   -> System.Uri
//   Plugin.Trust       -> ModuleTrust
// -----------------------------------------------------------------------------
using System;
using System.Collections.Generic;
using Slb.Ocean.Core;

namespace GrdeclPlugin
{
    public sealed class PluginEntity : Plugin
    {
        private static readonly Version PluginVersion = new Version(1, 0, 0);

        static PluginEntity()
        {
            PluginLog.Write("PluginEntity: статический конструктор");
        }

        public override string Name => "GRDECL print";

        public override string Description =>
            "GRDECL deck to watertight STL for 3D printing";

        public override string Author => "KELs";

        public override string Contact => "KELs";

        public override Uri PluginUri =>
            new Uri("https://github.com/KELs-truepunk/grdecl_to_obj");

        public override PluginIdentifier PluginId =>
            new PluginIdentifier("GrdeclPlugin", PluginVersion);

        public override string ImageResourceName => string.Empty;

        public override string AppVersion => "2018.2";

        public override ModuleTrust Trust => new ModuleTrust("Default");

        public override IEnumerable<ModuleReference> Modules =>
            new[] { new ModuleReference(typeof(GrdeclModule)) };

        public override IEnumerable<PluginIdentifier> Dependencies =>
            new List<PluginIdentifier>();
    }
}
#endif
