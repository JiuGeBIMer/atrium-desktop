using System.Numerics;
using Microsoft.UI;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Hosting;

namespace Atrium.Settings;

// The sidebar's list scrolls under its footer (the core's state, and an update when there is one). The
// list is drawn through a mask that fades it out above the footer, over the window's Mica: its own
// visual stays (input, focus, accessibility) but is not seen; a copy of it (a visual surface) is shown
// through the mask. The fade follows the footer's top, gliding when the update button comes or goes.
public sealed partial class MainWindow
{
    private const float SidebarFadeDip = 36;   // the fade's height above the footer
    private const float SidebarClearDip = 10;  // the list is gone this far above the footer's top
    private CompositionVisualSurface? _navSurface;
    private SpriteVisual? _navSprite;
    private CompositionLinearGradientBrush? _navMask;
    private float _navFadeTop = -1;

    private void InitSidebarFade()
    {
        var source = ElementCompositionPreview.GetElementVisual(Nav);
        var c = source.Compositor;
        _navSurface = c.CreateVisualSurface();
        _navSurface.SourceVisual = source;
        _navMask = c.CreateLinearGradientBrush();
        _navMask.MappingMode = CompositionMappingMode.Absolute;
        _navMask.ColorStops.Add(c.CreateColorGradientStop(0, Colors.Black));
        _navMask.ColorStops.Add(c.CreateColorGradientStop(1, Colors.Transparent));
        var brush = c.CreateMaskBrush();
        brush.Source = c.CreateSurfaceBrush(_navSurface);
        brush.Mask = _navMask;
        _navSprite = c.CreateSpriteVisual();
        _navSprite.Brush = brush;
        ElementCompositionPreview.SetElementChildVisual(NavHost, _navSprite);
        source.Opacity = 0; // the copy shows it
        NavHost.SizeChanged += (_, _) => UpdateSidebarFade(false);
        SidebarFooter.SizeChanged += (_, _) => UpdateSidebarFade(true);
    }

    private void UpdateSidebarFade(bool animate)
    {
        if (_navSurface == null || _navSprite == null || _navMask == null || NavHost.ActualHeight <= 0) return;
        var size = new Vector2((float)NavHost.ActualWidth, (float)NavHost.ActualHeight);
        _navSurface.SourceSize = size;
        _navSprite.Size = size;
        // The footer's top in the list's coordinates; the list's end can scroll up past it.
        float footerTop = (float)SidebarFooter.TransformToVisual(NavHost).TransformPoint(default).Y;
        float clear = size.Y - footerTop + SidebarClearDip;
        Nav.Padding = new Thickness(0, 0, 12, Math.Max(0, clear + SidebarFadeDip)); // the list's end comes to rest above the fade
        float end = footerTop - SidebarClearDip, start = end - SidebarFadeDip;
        if (!animate || _navFadeTop < 0)
        {
            _navMask.StartPoint = new Vector2(0, start);
            _navMask.EndPoint = new Vector2(0, end);
        }
        else if (Math.Abs(_navFadeTop - start) > 0.5f)
        {
            var c = _navMask.Compositor;
            var ease = c.CreateCubicBezierEasingFunction(new Vector2(0.2f, 0.8f), new Vector2(0.3f, 1f));
            foreach ((string property, float y) in new[] { ("StartPoint", start), ("EndPoint", end) })
            {
                var glide = c.CreateVector2KeyFrameAnimation();
                glide.InsertKeyFrame(1, new Vector2(0, y), ease);
                glide.Duration = TimeSpan.FromMilliseconds(260);
                _navMask.StartAnimation(property, glide);
            }
        }
        _navFadeTop = start;
    }
}
