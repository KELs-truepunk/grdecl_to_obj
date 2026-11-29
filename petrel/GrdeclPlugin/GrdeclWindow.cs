#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Dockable-окно Petrel, внутри которого живёт GrdeclPanel (WinForms).
//
// ToggleWindow требует переопределить 8 абстрактных методов. Для окна-инструмента,
// которое не привязано к объектам данных Petrel, достаточно заглушек:
//   CanShowTypeCore  -> 0 (показывать всегда; проверено по IL ToggleWindow.CanShowObject:
//                        значение 0 = true, 2 = false, иначе вызывается CanShowObjectCore);
//   CanShowObjectCore/ShowObjectCore/HideObjectCore/IsVisibleCore -> пустые;
//   GetVisibleObjectsEnumeratorCore -> null;
//   CreateControlCore -> наш UserControl;
//   DisposeControlCore -> освободить панель.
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

        protected override Control CreateControlCore()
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

        protected override void DisposeControlCore()
        {
            if (panel == null) return;
            panel.Dispose();
            panel = null;
        }

        protected override ToggleWindowTypeSupport CanShowTypeCore(Type domainObjType)
        {
            // 0 = окно доступно всегда (см. IL ToggleWindow.CanShowObject).
            return default(ToggleWindowTypeSupport);
        }

        protected override bool CanShowObjectCore(object domainObj) => false;

        protected override void ShowObjectCore(object domainObj) { }

        protected override void HideObjectCore(object domainObj) { }

        protected override bool IsVisibleCore(object domainObj) => false;

        protected override IEnumerator GetVisibleObjectsEnumeratorCore() => null;
    }
}
#endif
