#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Ocean 2018 module. Точные имена базовых классов, атрибутов и методов регистрации
// нужно сверить с Ocean SDK, установленным на Windows VM с Petrel 2018.
// Схема: зарегистрировать dockable-панель с GrdeclPanel и кнопку на ribbon,
// которая эту панель показывает. Qt-окно standalone-просмотрщика сюда не переносим.
// -----------------------------------------------------------------------------
using System;
using Ocean.Core;
using Petrel.GuiFramework;

namespace GrdeclPlugin
{
    public sealed class GrdeclModule : OceanModule
    {
        private GrdeclPanel panel;

        public override void Initialize(OceanApplication application)
        {
            panel = new GrdeclPanel();

            // TODO(Ocean SDK 2018): заменить на реальный вызов регистрации панели.
            // Примерный вид (уточнить по SDK):
            // var shell = application.GetService<IShell>();
            // shell.AddDockPanel(new DockPanelInfo("GRDECL", "GRDECL 3D print"), panel);
            // application.Ribbon.AddButton("GRDECL", "Печатная модель", () => shell.Show(panel));

            Console.WriteLine("GRDECL Ocean module initialized. Panel created.");
        }
    }
}
#endif
