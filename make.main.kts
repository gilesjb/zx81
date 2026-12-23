#!/usr/bin/env -S kotlin -Xjvm-default=all -cp /Users/giles/eclipse-workspace/jam/build/jam.jar

// @file:DependsOn("org.copalis:jam:0.9.5")

interface ZX81Programs : FileProject {

    fun sources() = sourceFiles("*.c")

    fun compile(src: File) : String {
        val path = fileSource(src).replace(".c", ".bin")
        exec("zcc", "+zx81", "-create-app", "-Cz--fast", "-o", buildPath("") + "/" + path, src.toString())
        return path
    }
    
    fun build() {
        for (src in sources()) {
            compile(src)
        }
    }
}

Project.run(ZX81Programs::class.java, ZX81Programs::build, args)
