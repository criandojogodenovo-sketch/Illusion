package android.view

open class View(val width: Int, val height: Int) {
    open fun getLocationOnScreen(out: IntArray) {
        out[0] = 16
        out[1] = 24
    }
}

open class WindowInsets {
    open fun getSystemWindowInsetTop() = 24
    fun getSystemWindowInsetBottom() = 32
    fun getSystemWindowInsetLeft() = 16
    fun getSystemWindowInsetRight() = 0
}
