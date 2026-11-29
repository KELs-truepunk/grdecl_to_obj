#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Ocean-модуль Petrel 2018.2.
//
// Проверено по IL из C:\Program Files\Schlumberger\Petrel 2018\Public:
//   Slb.Ocean.Core.ModuleAttribute(Type)      — атрибут уровня assembly;
//   Slb.Ocean.Petrel.Extensibility.PetrelModule — OnLoad(ModuleManifest)
//                                                 абстрактный, On* — virtual;
//   ModuleManifest.Add(Manifest)              — регистрация манифестов;
//   ToggleWindowManifest { Id, Factory }      — описание dockable-окна;
//   IToggleWindowService.Add/Remove           — сервис окон.
//
// Панель появляется в меню Window (View → Windows) Petrel.
// Кнопку на ribbon добавим отдельно, когда уточним CommandManifest.
// -----------------------------------------------------------------------------
using System;
using System.Diagnostics;
using Slb.Ocean.Core;
using Slb.Ocean.Petrel.Extensibility;
using Slb.Ocean.Petrel.UI;

[assembly: ModuleAttribute(typeof(GrdeclPlugin.GrdeclModule))]

namespace GrdeclPlugin
{
    public sealed class GrdeclModule : PetrelModule
    {
        private IToggleWindowService windowService;
        private ToggleWindowManifest windowManifest;

        /// <summary>
        /// Вызывается при загрузке модуля. Здесь регистрируются команды
        /// (CommandManifest) — пока их нет.
        /// </summary>
        protected override void OnLoad(ModuleManifest manifest)
        {
            Debug.WriteLine("GrdeclModule: OnLoad");
        }

        /// <summary>
        /// Фаза построения UI: регистрируем dockable-окно.
        /// </summary>
        protected override void OnIntegratePresentation(ModuleContext context)
        {
            try
            {
                windowService = CoreSystem.GetService<IToggleWindowService>();
                if (windowService == null)
                {
                    Debug.WriteLine("GrdeclModule: IToggleWindowService не найден");
                    return;
                }

                windowManifest = new ToggleWindowManifest
                {
                    Id = "GrdeclPrintWindow",
                    Factory = () => new GrdeclWindow()
                };
                windowService.Add(windowManifest);
                Debug.WriteLine("GrdeclModule: окно GRDECL зарегистрировано");
            }
            catch (Exception ex)
            {
                // Модуль не должен ронять Petrel при старте.
                Debug.WriteLine("GrdeclModule: ошибка регистрации окна: " + ex);
            }
        }

        protected override void OnDisintegrate(ModuleContext context)
        {
            try
            {
                if (windowService != null && windowManifest != null)
                    windowService.Remove(windowManifest);
            }
            catch (Exception ex)
            {
                Debug.WriteLine("GrdeclModule: ошибка удаления окна: " + ex);
            }
            finally
            {
                windowManifest = null;
                windowService = null;
            }
        }
    }
}
#endif
