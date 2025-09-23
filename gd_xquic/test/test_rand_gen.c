#include <stdlib.h>
#include <stdio.h>
#include <time.h>

#ifdef _WIN32
    #define my_snprintf	_snprintf
#else
    #define my_snprintf	snprintf
#endif

/// 生成wait_list
void
rand_gen(int size, int min_v, int max_v)
{
    int i, pos = 0;
    char str[2048];
    str[0] = 0;

    srand(time(NULL));

    for (i = 0; i < size; i++) {
        int n = rand();
        int busy_wait = (rand() % 5) ? 1 : 0;

        n = n % (max_v - min_v) + min_v;
        if (i > 0 && i % 5 == 4)
            pos += my_snprintf(str + pos, sizeof(str) - pos, "{%u, %u},\n", n, busy_wait);
        else
            pos += my_snprintf(str + pos, sizeof(str) - pos, "{%u, %u}, ", n, busy_wait);
    }
    printf("%s\n", str);
}

int
main(int argc, char** argv)
{
    rand_gen(100, 0, 1000 * 1000);
    return 0;
}
