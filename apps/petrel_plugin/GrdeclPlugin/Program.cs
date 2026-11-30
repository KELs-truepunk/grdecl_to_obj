#if !OCEAN_SDK
// Standalone-харнесс: позволяет проверить панель и P/Invoke без Petrel.
using System;
using System.Drawing;
using System.Windows.Forms;

namespace GrdeclPlugin
{
    internal static class Program
    {
        [STAThread]
        private static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var form = new Form
            {
                Text = "GRDECL print — test harness",
                Size = new Size(1100, 700),
                StartPosition = FormStartPosition.CenterScreen
            };
            form.Controls.Add(new GrdeclPanel());
            Application.Run(form);
        }
    }
}
#endif
