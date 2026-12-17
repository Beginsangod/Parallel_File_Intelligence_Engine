#include "cancel.h"

#include <stddef.h>

/*
 * Les operations atomiques s'ecrivent differemment selon le compilateur :
 * - MSVC (Visual Studio) : fonctions _Interlocked...
 * - GCC / Clang / MinGW  : fonctions __atomic_...
 * Le reste du moteur n'a pas a s'en soucier, il appelle cancel_flag_...().
 */
#ifdef _MSC_VER
#include <intrin.h>
#endif

void cancel_flag_reset(CancelFlag *flag) {
    if (flag == NULL) {
        return;
    }
#ifdef _MSC_VER
    _InterlockedExchange(&flag->requested, 0);
#else
    __atomic_store_n(&flag->requested, 0, __ATOMIC_SEQ_CST);
#endif
}

void cancel_flag_request(CancelFlag *flag) {
    if (flag == NULL) {
        return;
    }
#ifdef _MSC_VER
    _InterlockedExchange(&flag->requested, 1);
#else
    __atomic_store_n(&flag->requested, 1, __ATOMIC_SEQ_CST);
#endif
}

int cancel_flag_is_set(const CancelFlag *flag) {
    if (flag == NULL) {
        return 0;
    }
#ifdef _MSC_VER
    /* Compare a 0 et remplace par 0 : ne change rien, mais lit la valeur
     * de facon atomique (MSVC n'a pas de "load" atomique simple en C). */
    return _InterlockedCompareExchange((volatile long *)&flag->requested, 0, 0) != 0;
#else
    return __atomic_load_n(&flag->requested, __ATOMIC_SEQ_CST) != 0;
#endif
}
