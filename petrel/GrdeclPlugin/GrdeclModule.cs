#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Ocean-модуль Petrel 2018.2.
//
// Проверено по IL из C:\Program Files\Schlumberger\Petrel 2018\Public:
//   Slb.Ocean.Core.ModuleAttribute(Type)        — атрибут уровня assembly;
//   Slb.Ocean.Petrel.Extensibility.PetrelModule — OnLoad(ModuleManifest)
//                                                  абстрактный, On* — virtual;
//   ModuleManifest.Add(Manifest)                — регистрация манифестов;
//   ToggleWindowManifest { Id, Factory }        — описание dockable-окна.
//
// Важно: окно регистрируется в OnLoad через manifest.Add(...). Дальше
// PetrelModule сам вызывает ModuleManifest.Register(SystemState) на фазах
// Initialize / Integrate / IntegratePresentation — это штатный путь Ocean,
// в отличие от ручного IToggleWindowService.Add в OnIntegratePresentation.
//
// Диагностика: %TEMP%\GrdeclPlugin.log.
// -----------------------------------------------------------------------------
using System;
using Slb.Ocean.Core;
using Slb.Ocean.Petrel.Extensibility;
using Slb.Ocean.Petrel.UI;

[assembly: ModuleAttribute(typeof(GrdeclPlugin.GrdeclModule))]

namespace GrdeclPlugin
{
    public sealed class GrdeclModule : PetrelModule
    {
        private const string WindowId = "GrdeclPrintWindow";

        protected override void OnLoad(ModuleManifest manifest)
        {
            PluginLog.Write("GrdeclModule.OnLoad: manifest=" +
                            (manifest == null ? "<null>" : manifest.GetType().FullName));
            try
            {
                var windowManifest = new ToggleWindowManifest
                {
                    Id = WindowId,
                    Factory = () => new GrdeclWindow()
                };
                manifest.Add(windowManifest);
                PluginLog.Write("GrdeclModule.OnLoad: ToggleWindowManifest '" +
                                WindowId + "' добавлен");
            }
            catch (Exception ex)
            {
                PluginLog.Write("GrdeclModule.OnLoad: ошибка регистрации окна", ex);
            }
        }

        protected override void OnInitialize(ModuleContext context)
        {
            PluginLog.Write("GrdeclModule.OnInitialize");
        }

        protected override void OnIntegrate(ModuleContext context)
        {
            PluginLog.Write("GrdeclModule.OnIntegrate");
        }

        protected override void OnIntegratePresentation(ModuleContext context)
        {
            PluginLog.Write("GrdeclModule.OnIntegratePresentation");
        }

        protected override void OnDisintegrate(ModuleContext context)
        {
            PluginLog.Write("GrdeclModule.OnDisintegrate");
        }
    }
}
#endif
