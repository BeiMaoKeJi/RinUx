package io.sis.rinux.manager.ui

import android.app.Activity
import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat

/*
 * RinUx 默认配色 = NorPatch「CardLite」那套玫瑰灰粉。
 * 数值直接取自 NorPatch 的 NorPatchTheme.kt，保持两端观感一致；
 * 系统为 Android 12+ 时优先跟随壁纸取色（Monet）。
 */

val RinUxShapes = Shapes(
    extraSmall = RoundedCornerShape(14.dp),
    small = RoundedCornerShape(18.dp),
    medium = RoundedCornerShape(22.dp),
    large = RoundedCornerShape(26.dp),
    extraLarge = RoundedCornerShape(30.dp),
)

private val LightScheme = lightColorScheme(
    primary = Color(0xFFD15B7E),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFFFD9E2),
    onPrimaryContainer = Color(0xFF3F0019),
    secondary = Color(0xFF8E5967),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFFFD9E4),
    onSecondaryContainer = Color(0xFF390B1C),
    tertiary = Color(0xFF7C5A91),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFF4DAFF),
    onTertiaryContainer = Color(0xFF341843),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    background = Color(0xFFFFF8F9),
    onBackground = Color(0xFF211A1D),
    surface = Color(0xFFFFF8F9),
    onSurface = Color(0xFF211A1D),
    surfaceVariant = Color(0xFFF2DDE2),
    onSurfaceVariant = Color(0xFF514348),
    outline = Color(0xFF847479),
    outlineVariant = Color(0xFFD5C1C7),
    inverseSurface = Color(0xFF372E31),
    inverseOnSurface = Color(0xFFFFEDF0),
    inversePrimary = Color(0xFFFFB1C8),
    surfaceTint = Color(0xFFD15B7E),
)

private val DarkScheme = darkColorScheme(
    primary = Color(0xFFFFB1C8),
    onPrimary = Color(0xFF5E1133),
    primaryContainer = Color(0xFF7D2B4C),
    onPrimaryContainer = Color(0xFFFFD9E2),
    secondary = Color(0xFFE8BDC8),
    onSecondary = Color(0xFF472530),
    secondaryContainer = Color(0xFF603B46),
    onSecondaryContainer = Color(0xFFFFD9E4),
    tertiary = Color(0xFFD7BAEE),
    onTertiary = Color(0xFF2A0D39),
    tertiaryContainer = Color(0xFF432659),
    onTertiaryContainer = Color(0xFFF4DAFF),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    background = Color(0xFF191114),
    onBackground = Color(0xFFF0DEE2),
    surface = Color(0xFF191114),
    onSurface = Color(0xFFF0DEE2),
    surfaceVariant = Color(0xFF514348),
    onSurfaceVariant = Color(0xFFD5C1C7),
    outline = Color(0xFF9E8B90),
    outlineVariant = Color(0xFF514348),
    inverseSurface = Color(0xFFF0DEE2),
    inverseOnSurface = Color(0xFF372E31),
    inversePrimary = Color(0xFFD15B7E),
    surfaceTint = Color(0xFFFFB1C8),
)

/** 语义状态色（与 NorPatch StatusColors 一致，暗色自动换亮变体）。 */
object StatusColors {
    val Success = Color(0xFF2E7D32)
    val SuccessDark = Color(0xFF81C784)
    val Warning = Color(0xFFEF6C00)
    val WarningDark = Color(0xFFFFB74D)
    val Info = Color(0xFF1565C0)
    val InfoDark = Color(0xFF64B5F6)
    val Muted = Color(0xFF7E57C2)
    val MutedDark = Color(0xFFB39DDB)
}

@Composable
fun rinuxColorScheme(dark: Boolean): androidx.compose.material3.ColorScheme {
    val ctx = LocalContext.current
    return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
        if (dark) dynamicDarkColorScheme(ctx) else dynamicLightColorScheme(ctx)
    } else {
        if (dark) DarkScheme else LightScheme
    }
}

@Composable
fun RinUxTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    dynamicColor: Boolean = true,
    content: @Composable () -> Unit,
) {
    val scheme = if (dynamicColor) {
        rinuxColorScheme(darkTheme)
    } else {
        if (darkTheme) DarkScheme else LightScheme
    }

    val view = LocalView.current
    if (!view.isInEditMode) {
        SideEffect {
            val window = (view.context as Activity).window
            WindowCompat.getInsetsController(window, view).isAppearanceLightStatusBars = !darkTheme
        }
    }

    MaterialTheme(
        colorScheme = scheme,
        shapes = RinUxShapes,
        content = content,
    )
}
