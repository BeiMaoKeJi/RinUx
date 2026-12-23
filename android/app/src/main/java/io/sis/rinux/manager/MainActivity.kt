package io.sis.rinux.manager

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.asPaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material3.CenterAlignedTopAppBar
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat
import io.sis.rinux.manager.core.RinStateHolder
import io.sis.rinux.manager.ui.AppearancePage
import io.sis.rinux.manager.ui.FloatingDock
import io.sis.rinux.manager.ui.HomeLayoutCardLite
import io.sis.rinux.manager.ui.HomeTopBar
import io.sis.rinux.manager.ui.LogPage
import io.sis.rinux.manager.ui.PatchPage
import io.sis.rinux.manager.ui.Page
import io.sis.rinux.manager.ui.RNMPage
import io.sis.rinux.manager.ui.RinMPage
import io.sis.rinux.manager.ui.RinUxTheme
import io.sis.rinux.manager.ui.SuperUserPage
import io.sis.rinux.manager.ui.rememberScrollHide
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)

        setContent {
            RinUxTheme {
                val holder = remember { RinStateHolder() }
                val scope = rememberCoroutineScope()

                LaunchedEffect(Unit) {
                    while (true) {
                        holder.refresh()
                        delay(5_000)
                    }
                }

                var page by remember { mutableStateOf(Page.Home) }
                var appearance by remember { mutableStateOf(false) }

                /* 门控：没有内核核心（没 root）时只给首页与设置。 */
                val root = holder.status.kernelVersion != "offline"
                val pages = Page.visible(root)
                if (page !in pages) page = pages.first()
                val (scrollHide, connection) = rememberScrollHide()

                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .background(
                            Brush.verticalGradient(
                                0f to MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.55f),
                                0.35f to MaterialTheme.colorScheme.background,
                                1f to MaterialTheme.colorScheme.background,
                            )
                        )
                ) {
                    /* 顶部压一层浅色蒙版：标题、副标题在深色壁纸上也读得清 */
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .background(
                                Brush.verticalGradient(
                                    listOf(
                                        MaterialTheme.colorScheme.background.copy(alpha = 0.92f),
                                        MaterialTheme.colorScheme.background.copy(alpha = 0.55f),
                                        Color.Transparent,
                                    ),
                                    startY = 0f,
                                    endY = 620f,
                                )
                            )
                    )

                    Scaffold(
                        containerColor = Color.Transparent,
                        topBar = {
                            if (page == Page.Home && !appearance) {
                                HomeTopBar(
                                    state = holder,
                                    onRefresh = { scope.launch { holder.refresh() } },
                                    onAppearance = { appearance = true },
                                )
                            } else {
                                PageTopBar(
                                    title = if (appearance) "卡片外观" else page.label,
                                    onBack = {
                                        if (appearance) appearance = false else page = Page.Home
                                        scrollHide.visible = true
                                    },
                                )
                            }
                        },
                        modifier = Modifier.nestedScroll(connection),
                    ) { inner ->
                        when {
                            appearance -> AppearancePage(inner)
                            page == Page.Home -> HomeLayoutCardLite(
                                innerPadding = inner,
                                state = holder,
                                onPatch = { page = Page.Patch },
                            )
                            page == Page.Patch -> PatchPage(inner)
                            page == Page.Settings -> AppearancePage(inner)
                            page == Page.SuperUser -> SuperUserPage(inner, holder)
                            page == Page.RinM -> RinMPage(inner, holder)
                            page == Page.RNM -> RNMPage(inner, holder)
                            page == Page.Log -> LogPage(inner, holder)
                        }
                    }

                    val navBottom = WindowInsets.navigationBars.asPaddingValues().calculateBottomPadding()
                    FloatingDock(
                        pages = pages,
                        selected = pages.indexOf(page).coerceAtLeast(0),
                        onSelect = { index ->
                            pages.getOrNull(index)?.let { page = it }
                            appearance = false
                            scrollHide.visible = true
                        },
                        visible = scrollHide.visible,
                        modifier = Modifier
                            .align(Alignment.BottomCenter)
                            .padding(bottom = navBottom + 14.dp),
                    )
                }
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun PageTopBar(title: String, onBack: () -> Unit) {
    CenterAlignedTopAppBar(
        title = {
            Text(
                text = title,
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.SemiBold,
            )
        },
        navigationIcon = {
            IconButton(onClick = onBack) {
                Icon(Icons.Filled.ArrowBack, contentDescription = "返回")
            }
        },
        colors = TopAppBarDefaults.centerAlignedTopAppBarColors(containerColor = Color.Transparent),
    )
}
