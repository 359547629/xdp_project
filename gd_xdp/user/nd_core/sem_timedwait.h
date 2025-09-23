//
//  sem_timedwait.h
//  ECICommLib
//
//  Created by simpossible on 2017/5/23.
//  Copyright © 2017年 Ahead. All rights reserved.
//

#ifndef sem_timedwait_h
#define sem_timedwait_h

#include <stdio.h>

int sem_timedwait (
                   sem_t *sem,
                   const struct timespec *abs_timeout);

#endif /* sem_timedwait_h */
