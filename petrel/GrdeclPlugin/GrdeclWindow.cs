#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Dockable-окно Petrel, внутри которого живёт GrdeclPanel (WinForms).
//
// ToggleWindow требует переопределить 8 абстрактных методов. Для окна-инструмента,
// которое не привязано к объектам данных Petrel, достаточно заглушек:
//   CanShowTypeCore  -> ToggleWindowTypeSupport.All (окно доступно всегда);
//   CanShowObjectCore/ShowObjectCore/HideObjectCore/IsVisibleCore -> пустые;
//   GetVisibleObjectsEnumeratorCore -> null;
//   CreateControlCore -> наша панель;
//   DisposeControlCore -> освободить панель.
//
// Диагностика: %TEMP%\GrdeclPlugin.log.
// -----------------------------------------------------------------------------
using System;
using System.Collections;
using System.Windows.Forms;
using Slb.Ocean.Petrel.UI;

namespace GrdeclPlugin
{
    public sealed class GrdeclWindow : ToggleWindow
    {
        private GrdeclPanel panel;

        // Petrel подписывает вкладку окна через ToString(); без этого в заголовке
        // видно полное имя типа — "GrdeclPlugin.GrdeclWindow".
        public override string ToString() => "GRDECL";

        protected override Control CreateControlCore()
        {
            PluginLog.Write("GrdeclWindow.CreateControlCore");
            try
            {
                if (panel == null)
                {
                    panel = new GrdeclPanel
                    {
                        Dock = DockStyle.Fill,
                        Text = "GRDECL"
                    };
                }
                return panel;
            }
            catch (Exception ex)
            {
                PluginLog.Write("CreateControlCore: ошибка создания панели", ex);
                throw;
            }
        }

        protected override void DisposeControlCore()
        {
            PluginLog.Write("GrdeclWindow.DisposeControlCore");
            if (panel == null) return;
            panel.Dispose();
            panel = null;
        }

        protected override ToggleWindowTypeSupport CanShowTypeCore(Type domainObjType)
        {
            // All = 0, Some = 1, None = 2 — окно-инструмент доступно всегда.
            return ToggleWindowTypeSupport.All;
        }

        protected override bool CanShowObjectCore(object domainObj) => false;

        protected override void ShowObjectCore(object domainObj) { }

        protected override void HideObjectCore(object domainObj) { }

        protected override bool IsVisibleCore(object domainObj) => false;

        protected override IEnumerator GetVisibleObjectsEnumeratorCore() => null;
    }
}
#endif
