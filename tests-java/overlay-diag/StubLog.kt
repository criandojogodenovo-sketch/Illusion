package android.util

object Log {
    val lines = mutableListOf<String>()
    var attempts = 0
    var fail = false

    fun i(tag: String, message: String): Int {
        check(tag == "ILLUSION/OVERLAY")
        attempts++
        if (fail) error("Log indisponível")
        lines += message
        return 0
    }
}
