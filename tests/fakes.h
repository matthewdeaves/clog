/* For mutation testing: Mull does not mutate a call that a macro renamed,
   so the symbols are renamed instead of the -D the other builds use */
#pragma redefine_extname gettimeofday fake_gettimeofday
#pragma redefine_extname fsync fake_fsync
#pragma redefine_extname fflush fake_fflush
#pragma redefine_extname fclose fake_fclose
#pragma redefine_extname fwrite fake_fwrite
#pragma redefine_extname ftell fake_ftell
#pragma redefine_extname fopen fake_fopen
#pragma redefine_extname vsnprintf fake_vsnprintf
