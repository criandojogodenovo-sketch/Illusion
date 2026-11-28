package vv.goni.editor

// ILLUSION 1.2.1 (HOTFIX DO OVERLAY) — O HOST DO OVERLAY COMPOSE NA VvActivity.
//
// A VvActivity é uma NativeActivity (o ciclo de vida do platform/main.cpp
// é intocável) — o overlay Compose vive numa JANELA PRÓPRIA (Dialog
// translúcido) composta POR CIMA do surface nativo: o viewport 3D da
// engine segue renderizando no fundo (o compositor junta as duas
// superfícies — ZERO conflito EGL/hwui), e os painéis Compose ocupam as
// faixas de sempre (toolbar/hierarquia/inspector/baixo).
//
// 1.2.1 — A REGRESSÃO DO C33 (1600×720 px, 800×360 dp): o Dialog NATIVO
// nascia com a LARGURA PADRÃO DA PLATAFORMA (~320 dp) em vez de ecrã
// inteiro. O conteúdo Compose era medido nessa janela de 320 dp: o
// `wide` (baseado em LocalConfiguration.screenWidthDp = 800) dizia
// "dockado", mas o `maxWidth` real do BoxWithConstraints era 320 dp — a
// Row transbordava, o inspector (o último filho fixo) ficava solto no
// centro e a hierarquia desaparecia; o viewport era uma fatia. A cura é
// a janela em MATCH_PARENT REAL (sem a largura de diálogo), com um tema
// NÃO-flutuante e sem decoração do sistema:
//
//   · Dialog(activity, R.style.Theme_Illusion_Overlay) — windowIsFloating
//     = false (o PhoneWindow deixa de aplicar a windowMinWidthMajor/Minor
//     da plataforma), windowBackground transparente e sem o 9-patch do
//     diálogo (as faixas pretas laterais eram o fundo/inset do diálogo);
//   · setLayout(MATCH_PARENT, MATCH_PARENT) ANTES e DEPOIS do show() +
//     o layoutParams do decor pai forçado a MATCH_PARENT (o Dialog.show()
//     pode repor os atributos da janela no addView);
//   · decorFitsSystemWindows(false) (API 30+) ou os flags LEGACY
//     LAYOUT_STABLE|LAYOUT_FULLSCREEN|LAYOUT_HIDE_NAVIGATION (API 24-29)
//     — os insets chegam INTEIROS ao Compose e são aplicados UMA vez na
//     raiz do EditorOverlayScreen (nenhum painel aplica de novo);
//   · FLAG_LAYOUT_IN_SCREEN | FLAG_LAYOUT_NO_LIMITS + o cutout em
//     shortEdges (a janela cobre o ecrã físico; as barras/não ficam por
//     cima do editor);
//   · SEM scrim/dim (o viewport é a cena em vivo).
//
// O DIAGNÓSTICO (a pedido do dono): cada valor de medida é logado em
// runtime com a tag GONI_UI — a janela REAL (displayMetrics /
// currentWindowMetrics), os atributos do Dialog, o decor, os insets da
// raiz e o tamanho da janela visível. O mesmo número aparece no
// DiagnosticStrip do editor (a prova visual no screenshot do device).

import android.app.Activity
import android.app.Dialog
import android.graphics.Color
import android.graphics.Rect
import android.graphics.drawable.ColorDrawable
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowManager
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.lifecycle.ViewModelStore
import androidx.lifecycle.ViewModelStoreOwner
import androidx.lifecycle.setViewTreeViewModelStoreOwner
import androidx.savedstate.SavedStateRegistry
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner
import vv.goni.R

private const val TAG = "GONI_UI"

private fun logOverlay(msg: String) {
    Log.i(TAG, "overlay: $msg")
}

/** os LayoutParams legíveis (-1 = MATCH_PARENT, -2 = WRAP_CONTENT). */
private fun lp(v: Int?): String = when (v) {
    -1 -> "MATCH_PARENT"
    -2 -> "WRAP_CONTENT"
    null -> "null"
    else -> v.toString()
}

/** Os owners que o Compose exige (o padrão do ComponentActivity, manual). */
class OverlayLifecycleOwner : LifecycleOwner, SavedStateRegistryOwner,
    ViewModelStoreOwner {
    private val lifecycleRegistry = LifecycleRegistry(this)
    private val savedStateRegistryController =
        SavedStateRegistryController.create(this)
    private val store = ViewModelStore()

    override val lifecycle: Lifecycle get() = lifecycleRegistry
    override val savedStateRegistry: SavedStateRegistry
        get() = savedStateRegistryController.savedStateRegistry
    override val viewModelStore: ViewModelStore get() = store

    fun performRestore(savedState: Bundle?) {
        savedStateRegistryController.performRestore(savedState)
    }

    fun handleLifecycleEvent(event: Lifecycle.Event) {
        lifecycleRegistry.handleLifecycleEvent(event)
    }
}

/** O overlay de CADA activity (uma editora por processo — a mapa por activity). */
private val overlays = HashMap<Activity, Pair<OverlayLifecycleOwner, Dialog>>()

/**
 * Força a janela do overlay a ECRÃ INTEIRO. É chamada ANTES do show() (o
 * atributo entra no addView) e DEPOIS (o Dialog.show() pode repor os
 * atributos no WindowManager). Sem isto o PhoneWindow aplica a largura
 * mínima de diálogo da plataforma — a causa da janela de 320 dp.
 */
private fun forceFullscreenWindow(activity: Activity, w: android.view.Window) {
    w.setBackgroundDrawable(ColorDrawable(Color.TRANSPARENT))
    w.setLayout(
        ViewGroup.LayoutParams.MATCH_PARENT,
        ViewGroup.LayoutParams.MATCH_PARENT,
    )
    w.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING)
    // o overlay NÃO escurece o fundo (o viewport é a cena em vivo)
    w.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND)
    @Suppress("DEPRECATION")
    w.addFlags(
        WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN or
            WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS or
            WindowManager.LayoutParams.FLAG_LAYOUT_INSET_DECOR,
    )
    if (Build.VERSION.SDK_INT >= 30) {
        // o contrato moderno: a decoração NÃO consome os insets — o Compose
        // recebe-os inteiros e aplica UMA vez na raiz
        w.setDecorFitsSystemWindows(false)
        @Suppress("DEPRECATION")
        w.decorView.systemUiVisibility =
            activity.window.decorView.systemUiVisibility or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
    } else {
        @Suppress("DEPRECATION")
        w.decorView.systemUiVisibility =
            activity.window.decorView.systemUiVisibility or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
    }
    w.decorView.setPadding(0, 0, 0, 0)
    // o FrameLayout pai do decor também em MATCH_PARENT (o diálogo nativo
    // pode ter nascido com WRAP_CONTENT no pai)
    (w.decorView.parent as? ViewGroup)?.let { p ->
        p.layoutParams = ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.MATCH_PARENT,
        )
    }
    w.decorView.requestLayout()
}

/**
 * O log da janela REAL — a evidência que o dono pediu: o display, a
 * configuração (dp), os atributos do Dialog, o decor, a janela visível e
 * os insets da raiz. Tudo em px E dp para o relatório.
 */
private fun logWindow(activity: Activity, dialog: Dialog, where: String) {
    try {
        val dm = activity.resources.displayMetrics
        val cfg = activity.resources.configuration
        logOverlay(
            "$where display=${dm.widthPixels}x${dm.heightPixels}px " +
                "density=${dm.density} (${cfg.screenWidthDp}x${cfg.screenHeightDp}dp)",
        )
        val w = dialog.window
        val decor = w?.decorView
        val attrs = w?.attributes
        logOverlay(
            "$where dialog attrs=${lp(attrs?.width)}x${lp(attrs?.height)} " +
                "type=${attrs?.type} flags=0x${java.lang.Integer.toHexString(attrs?.flags ?: 0)}",
        )
        if (decor != null) {
            val inWindow = IntArray(2)
            val onScreen = IntArray(2)
            decor.getLocationInWindow(inWindow)
            decor.getLocationOnScreen(onScreen)
            logOverlay(
                "$where decor=${decor.width}x${decor.height}px " +
                    "locWindow=(${inWindow[0]},${inWindow[1]}) " +
                    "locScreen=(${onScreen[0]},${onScreen[1]}) " +
                    "padding L${decor.paddingLeft} T${decor.paddingTop} " +
                    "R${decor.paddingRight} B${decor.paddingBottom}",
            )
        }
        // a janela VISÍVEL (o frame que o sistema dá ao conteúdo)
        val visible = Rect()
        decor?.getWindowVisibleDisplayFrame(visible)
        logOverlay("$where visibleFrame=$visible")
        // a janela REAL do WindowManager (API 30+) ou o display (legacy)
        if (Build.VERSION.SDK_INT >= 30) {
            val m = activity.windowManager.currentWindowMetrics
            val sb = m.windowInsets.getInsets(WindowInsets.Type.systemBars())
            logOverlay(
                "$where currentWindowMetrics=${m.bounds.width()}x${m.bounds.height()} " +
                    "bounds=${m.bounds} systemBars=L${sb.left} T${sb.top} " +
                    "R${sb.right} B${sb.bottom}",
            )
        } else {
            @Suppress("DEPRECATION")
            val d = activity.windowManager.defaultDisplay
            val p = android.graphics.Point()
            d.getSize(p)
            logOverlay("$where displaySize=${p.x}x${p.y}px")
        }
        // os insets da RAIZ do diálogo (o que o Compose vai receber)
        val ri = decor?.rootWindowInsets
        if (ri != null) {
            if (Build.VERSION.SDK_INT >= 30) {
                val sb = ri.getInsets(WindowInsets.Type.systemBars())
                val cut = ri.displayCutout
                logOverlay(
                    "$where rootInsets systemBars=L${sb.left} T${sb.top} " +
                        "R${sb.right} B${sb.bottom} " +
                        "cutout=L${cut?.safeInsetLeft ?: 0} T${cut?.safeInsetTop ?: 0} " +
                        "R${cut?.safeInsetRight ?: 0} B${cut?.safeInsetBottom ?: 0}",
                )
            } else {
                @Suppress("DEPRECATION")
                logOverlay(
                    "$where rootInsets systemWindow=" +
                        "L${ri.systemWindowInsetLeft} T${ri.systemWindowInsetTop} " +
                        "R${ri.systemWindowInsetRight} B${ri.systemWindowInsetBottom}",
                )
            }
        } else {
            logOverlay("$where rootInsets=null (ainda sem attach)")
        }
    } catch (t: Throwable) {
        logOverlay("$where log falhou: ${t.javaClass.simpleName}: ${t.message}")
    }
}

object OverlayHost {

    /** Mostra (ou mantém) o overlay do editor na activity dada. */
    @JvmStatic   // a VvActivity (Java) chama por nome estático
    fun attach(activity: Activity) {
        if (overlays.containsKey(activity)) return   // já está de pé
        val owner = OverlayLifecycleOwner()
        owner.performRestore(null)
        owner.handleLifecycleEvent(Lifecycle.Event.ON_CREATE)

        logOverlay("attach: a criar o Dialog em ecrã inteiro")
        val dialog = Dialog(activity, R.style.Theme_Illusion_Overlay)
        dialog.window?.let { w ->
            forceFullscreenWindow(activity, w)
            w.setWindowAnimations(0)
            logWindow(activity, dialog, "antes do show")
        }
        dialog.setOnShowListener {
            dialog.window?.let { w ->
                forceFullscreenWindow(activity, w)
                logWindow(activity, dialog, "onShow")
            }
        }
        val compose = ComposeView(activity).apply {
            setContent {
                IllusionTheme {
                    EditorOverlayScreen(
                        modifier = Modifier.fillMaxSize(),
                    )
                }
            }
        }
        // os owners no DECOR do diálogo (o ComposeView procura por aqui)
        val decor = dialog.window?.decorView
        if (decor != null) {
            decor.setViewTreeLifecycleOwner(owner)
            decor.setViewTreeViewModelStoreOwner(owner)
            decor.setViewTreeSavedStateRegistryOwner(owner)
        }
        dialog.setContentView(
            compose,
            ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT,
            ),
        )
        dialog.setCancelable(false)   // o voltar é tratado DENTRO do editor
        dialog.show()

        // o show() pode repor os atributos — força OUTRA vez e mede depois
        dialog.window?.let { w ->
            forceFullscreenWindow(activity, w)
            logWindow(activity, dialog, "depois do show")
            w.decorView.post {
                forceFullscreenWindow(activity, w)
                logWindow(activity, dialog, "depois do layout")
            }
        }

        owner.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
        overlays[activity] = owner to dialog

        // a ponte acorda com o overlay (o poll + o primeiro snapshot)
        EditorClient.start()
        // os painéis C++ cedem o lugar à UI reconstruída (o fallback devolve)
        EditorClient.send("setOverlay", "on" to true)
    }

    @JvmStatic
    fun detach(activity: Activity) {
        val pair = overlays[activity] ?: return
        val (owner, dialog) = pair
        owner.handleLifecycleEvent(Lifecycle.Event.ON_PAUSE)
        try {
            dialog.dismiss()
        } catch (_: Throwable) {
        }
        owner.handleLifecycleEvent(Lifecycle.Event.ON_DESTROY)
        overlays.remove(activity)
    }

    @JvmStatic
    fun destroy(activity: Activity) {
        detach(activity)
        EditorClient.stop()
    }
}
