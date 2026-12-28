using Microsoft.UI.Xaml;

namespace TaskbarGroup.Manager;

public partial class App : Application
{
    private Window? window;

    public App()
    {
        InitializeComponent();
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        window = new ManagerWindow();
        window.Activate();
    }
}
