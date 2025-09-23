/** Copyright (c) All rights reserved.
 * 
 * File:		nd_queue.h   
 * Version：	1.0
 * Author:		Fan tao tao
 * Email:	    359547629@qq.com
 * Date:		2016/08/02
 * Note:		
 *
 */
#ifndef __ND_QUEUE_H_20160802__
#define __ND_QUEUE_H_20160802__

#include "nd_typedef.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nd_queue_s  nd_queue_t;
typedef struct nd_queue_s  nd_queue_node_t;
struct nd_queue_s
{
	nd_queue_t*	prev;
	nd_queue_t*	next;
};

/** 队列操作
* 1. 初始队列为空时,仅有一个头尾指针分别指向自己的哨兵节点(也可以认为是一对)
* 2. 数据的插入操作,总是在这个哨兵节点之间进行
* 3. 哨兵节点的prev指针总是指向队列的尾节点
* 4. 哨兵节点的next指针总是指向队列的头节点
* 注意:
* a. 读取/移除 队列的有效元素前,必须判断队列是否为空
* b. 插入节点无需判断
*/

#define nd_queue_init(q)				do{(q)->prev = (q); (q)->next = (q);}while(0)
#define nd_queue_clear(q)				do{(q)->prev = (q); (q)->next = (q);}while(0)
#define nd_queue_is_empty(h)			((h) == (h)->prev)
#define nd_qnode_node_init(q)
#define nd_queue_head(h)				((h)->next)
#define nd_queue_tail(h)				((h)->prev)
#define nd_queue_insert_head(h, x)		do{(x)->next = (h)->next; (x)->next->prev = (x); (h)->next = (x); (x)->prev = (h);}while(0)
#define nd_queue_insert_tail(h, x)		do{(x)->prev = (h)->prev; (x)->prev->next = (x); (h)->prev = (x); (x)->next = (h);}while(0)
#define nd_queue_insert_before(pos, val)	do{(val)->prev = (pos)->prev; (val)->prev->next = (val); (pos)->prev = (val); (val)->next = (pos);}while(0)
#define nd_queue_insert_after(pos, val)		do{(val)->next = (pos)->next; (val)->next->prev = (val); (pos)->next = (val); (val)->prev = (pos);}while(0)
/// 注意: 移除元素前,必须判断队列是否为空
#define nd_queue_remove(x)				do{(x)->prev->next = (x)->next; (x)->next->prev = (x)->prev;}while(0)
#define nd_queue_for_each(tmp, h)		for ((tmp) = (h)->next; (tmp) != (h); (tmp) = (tmp)->next)

#define nd_queue_data(q, type, field)   (type *) ((nd_uint8_t *)q - nd_offsetof(type, field))

/// 从@h copy 到 @n, 并清空@h
#define nd_queue_copy(h, n)         do{(n)->prev = (h)->prev; (n)->next = (h)->next; (n)->prev->next = (n); (n)->next->prev = (n); (h)->prev = (h); (h)->next = (h);}while(0)

/// 将@n 合并到 @h
#define nd_queue_merge(h, n)        do{(h)->prev->next = (n)->next; (n)->next->prev = (h)->prev; (h)->prev = (n)->prev; (h)->prev->next = h;}while(0)

#ifdef __cplusplus
}
#endif

#endif /// __ND_QUEUE_H_20160802__
