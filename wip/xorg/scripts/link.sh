N=/home/claude/nir
ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -T $N/lib/libc/user.ld -o bin/Xnirmala $N/build/lib/libc/crt0.o obj/*.o pobj/*.o fobj/*.o zobj/*.o compat/sha1.o $N/build/lib/libc/libc.a "$@"
