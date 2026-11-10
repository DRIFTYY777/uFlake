#if !defined(ELF_LOADER_H_)
#define ELF_LOADER_H_

#include "stdbool.h"

void init_elf_loader(void);
bool run_elf_sd(const char *elf_path);
bool run_elf_sd_with_args(const char *elf_path, int argc, char **argv);

#endif // ELF_LOADER_H_
