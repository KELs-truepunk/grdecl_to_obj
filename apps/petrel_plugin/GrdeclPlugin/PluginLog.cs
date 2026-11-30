// -----------------------------------------------------------------------------
// Простейший лог в %TEMP%\GrdeclPlugin.log.
//
// Нужен и standalone-харнессу, и плагину в Petrel: Petrel не показывает
// Debug.WriteLine, а при старте плагина важно понять, загрузился ли модуль
// и нашёлся ли IToggleWindowService.
// -----------------------------------------------------------------------------
using System;
using System.IO;

namespace GrdeclPlugin
{
    internal static class PluginLog
    {
        private static readonly string LogPath =
            Path.Combine(Path.GetTempPath(), "GrdeclPlugin.log");

        public static void Write(string message)
        {
            try
            {
                File.AppendAllText(
                    LogPath,
                    DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "  " + message +
                    Environment.NewLine);
            }
            catch
            {
                // Лог не должен ронять приложение.
            }
        }

        public static void Write(string message, Exception ex)
        {
            Write(message + Environment.NewLine + ex);
        }
    }
}
