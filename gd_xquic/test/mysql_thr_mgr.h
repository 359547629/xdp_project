#ifndef __MYSQL_THR_MGR_H__
#define __MYSQL_THR_MGR_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <nd_core/nd_core.h>

#define NUM_PARTITIONS 8

typedef nd_uint_t my_thread_id;

typedef struct
{
    my_thread_id thread_id;
}THD;

typedef struct 
{
#define MAX_THD_ARRAY_SIZE  1024
    THD *thd[MAX_THD_ARRAY_SIZE];
    int size;
}THD_array;

typedef struct 
{
#define MAX_THD_ID_ARRAY_SIZE  1024
    my_thread_id ids[MAX_THD_ID_ARRAY_SIZE];
    int size;
}Thread_id_array;

typedef struct
{
    my_thread_id reserved_thread_id;
    THD_array thd_list[NUM_PARTITIONS];

    Thread_id_array thread_ids;

    nd_cond_t COND_thd_list[NUM_PARTITIONS];

    // Mutexes that guard thd_list partitions
    nd_mutex_t LOCK_thd_list[NUM_PARTITIONS];
    // Mutexes used to guard removal of elements from thd_list partitions.
    nd_mutex_t LOCK_thd_remove[NUM_PARTITIONS];
    // Mutex protecting thread_ids
    nd_mutex_t LOCK_thread_ids;

    // Count of active threads which are running queries in the system.
    nd_atom_t atomic_num_thread_running;

    // Cumulative number of threads created by mysqld daemon.
    nd_atom_t atomic_thread_created;

    // Counter to assign thread id.
    my_thread_id thread_id_counter;
}Global_THD_manager;

#ifdef __cplusplus
}
#endif
#endif /// __MYSQL_THR_MGR_H__