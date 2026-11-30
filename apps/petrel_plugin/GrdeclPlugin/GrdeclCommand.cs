#if OCEAN_SDK
// -----------------------------------------------------------------------------
// Команда ribbon «GRDECL»: повторное открытие нашей dockable-панели.
//
// Окно уже зарегистрировано через ToggleWindowManifest, поэтому команда просто
// просит Petrel показать экземпляр GrdeclWindow. Если API недоступен, ошибка
// пишется в %TEMP%\GrdeclPlugin.log и не ломает Petrel: окно по-прежнему можно
// открыть через View → Window → GRDECL.
// -----------------------------------------------------------------------------
using System;
using Slb.Ocean.Petrel;
using Slb.Ocean.Petrel.Commands;

namespace GrdeclPlugin
{
    internal sealed class GrdeclShowWindowCommand : SimpleCommandHandler
    {
        public const string Id = "GrdeclPlugin.ShowWindow";

        public override bool CanExecute(Slb.Ocean.Petrel.Contexts.Context context)
        {
            return true;
        }

        public override void Execute(Slb.Ocean.Petrel.Contexts.Context context)
        {
            PluginLog.Write("GrdeclShowWindowCommand.Execute");
            try
            {
                PetrelProject.ToggleWindows.Add(new GrdeclWindow());
            }
            catch (Exception ex)
            {
                PluginLog.Write("Не удалось открыть окно GRDECL из команды", ex);
            }
        }
    }
}
#endif
