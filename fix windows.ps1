Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
using System.Collections.Generic;

public class WinAPI {
	[DllImport("user32.dll")]
	public static extern bool GetClassName(IntPtr hWnd, System.Text.StringBuilder lpClassName, int nMaxCount);

	[DllImport("user32.dll")]
	public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

	[DllImport("user32.dll")]
	public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

	[StructLayout(LayoutKind.Sequential)]
	public struct RECT {
		public int Left, Top, Right, Bottom;
	}

	[DllImport("user32.dll")]
	public static extern bool SetWindowPos(IntPtr hWnd, IntPtr hWndInsertAfter, int X, int Y, int cx, int cy, uint uFlags);
	
	[DllImport("user32.dll")]
	public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

	public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

	public static List<IntPtr> GetAllWindows() {
		List<IntPtr> windowHandles = new List<IntPtr>();
		EnumWindows((hWnd, lParam) => { 
			windowHandles.Add(hWnd);
			return true; 
		}, IntPtr.Zero);
		return windowHandles;
	}

	[DllImport("user32.dll")]
	public static extern uint GetDpiForWindow(IntPtr hWnd);
}
"@

# Mapping of EXE name + window class to position and size
# Note: These numbers represent pixels at 100% scale factor.
# Since this app is not DPI aware, it does everything at 100% and the OS scales when calling the API functions.
$windowMappings = @{
	"palemoon|MozillaWindowClass" = @{ X = 550; Y = 0; Width = 2740; Height = 2125 }
	"OUTLOOK|rctrl_renwnd32" = @{ X = 909; Y = 183; Width = 2012; Height = 1736 }
	"notepad++|Notepad++" = @{ X = 570; Y = 110; Width = 1450; Height = 1210 }
	"chrome|Chrome_WidgetWin_1" = @{ X = 483; Y = 0; Width = 2868; Height = 2125 }
	"SystemInformer|MainWindowClassName" = @{ X = 995; Y = 370; Width = 570; Height = 700 }
	"idea64|SunAwtFrame" = @{ X = 460; Y = 0; Width = 2920; Height = 2125 }
	"vmware|VMUIFrame" = @{ X = 480; Y = 0; Width = 2840; Height = 2125 }
}

$windows = [WinAPI]::GetAllWindows()
Write-Host ("Window class              Handle      X     Y    W    H")
foreach ($hWnd in $windows) {
	# Get process ID of the window
	$procId = $0
	$null = [WinAPI]::GetWindowThreadProcessId($hWnd, [ref]$procId)
	$process = Get-Process -Id $procId -ErrorAction SilentlyContinue
	if (-not $process) { continue }
	
	$exeName = $process.ProcessName

	# Get window class name
	$classNameBuilder = New-Object System.Text.StringBuilder 256
	[WinAPI]::GetClassName($hWnd, $classNameBuilder, $classNameBuilder.Capacity) | Out-Null
	$className = $classNameBuilder.ToString()
	
	# Check if this window matches our mapping
	$key = "$exeName|$className"
	if ($windowMappings.ContainsKey($key)) {
		$pos = $windowMappings[$key]
		
		# Get the current window size
		$rect = New-Object WinAPI+RECT
		[WinAPI]::GetWindowRect($hWnd, [ref]$rect) | Out-Null
		$currentWidth = $rect.Right - $rect.Left
		$currentHeight = $rect.Bottom - $rect.Top

		# Skip resizing if the window is smaller than half the desired size
		if ($currentWidth -lt ($pos.Width / 2) -or $currentHeight -lt ($pos.Height / 2)) {
			continue
		}
		
		$result = [WinAPI]::SetWindowPos($hWnd, [IntPtr]::Zero, $pos.X, $pos.Y, $pos.Width, $pos.Height, 0)
		if ($result) {
			Write-Host ("{0,-25} {1:X8}    {2,-4} {3,-4} {4,-4} {5,-4}" -f $className, [int]$hWnd, $pos.X, $pos.Y, $pos.Width, $pos.Height)
		}
		else {
			Write-Host ("Failed to moved {0} ({1:X8})" -f $className, [int]$hWnd)
		}
	}
}
