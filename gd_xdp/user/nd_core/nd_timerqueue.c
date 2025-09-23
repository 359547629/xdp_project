#include "nd_timerqueue.h"

nd_timer_que_t*
nd_timer_que_create(nd_timer_que_param_t *param)
{
	nd_timer_que_t *q;
	q = malloc(sizeof(nd_timer_que_t));
	if (!q)
		return NULL;

	memset(q, 0, sizeof(nd_timer_que_t));

	q->heap = nd_min_heap_create(param->heap_size);
	if (!q->heap) {
		free(q);
		return NULL;
	}

	if (param->has_wheel) {
		q->wheel = nd_wheel_create(&param->wheel_param);
		if (q->wheel)
			nd_wheel_init_baseval(q->wheel, nd_get_ts());
	}

	nd_queue_init(&q->wait_list);

	return q;
}

void
nd_timer_que_destroy(nd_timer_que_t *tq)
{
	if (!tq)
		return;

	if (tq->heap) {
		nd_min_heap_destroy(tq->heap);
	}

	if (tq->wheel) {
		nd_wheel_destroy(tq->wheel);
	}

	free(tq);
}

nd_uint64_t
nd_timer_que_cal_next_expire_tv(nd_timer_que_t *tq, nd_uint64_t curr_us, nd_uint64_t max_us)
{
	nd_heap_node_t *node;
	nd_uint64_t w_tv, h_tv;

	w_tv = max_us;
	h_tv = max_us;

	if (tq->wheel) {
		if (nd_wheel_next_expire(tq->wheel)) {
			return 0;
		}
		else {
			nd_wheel_item_t *wit = nd_wheel_next_wait(tq->wheel, max_us);
			if (wit) {
				nd_tq_node_t *wn = nd_container_of(wit, nd_tq_node_t, wnode);
				if (wn->node.key > curr_us) {
					w_tv = wn->node.key - curr_us;
					if (w_tv > max_us) w_tv = max_us;
				}
				else {
					return 0;
				}
			}
		}
	}

	node = nd_min_heap_first(tq->heap);
	if (node) {
		nd_tq_node_t *tn = nd_container_of(node, nd_tq_node_t, node);
		if (tn->node.key > curr_us) {
			h_tv = tn->node.key - curr_us;
			if (h_tv > max_us) h_tv = max_us;
		}
		else {
			return 0;
		}
	}

	return nd_min(w_tv, h_tv);
}

void
nd_timer_que_dispatch(nd_timer_que_t *tq, nd_uint64_t expire_tm, nd_uint64_t limited_tm, int limited_cnt)
{
	nd_uint64_t curr_tm, begin_tm;
	nd_heap_node_t *node;
	int cnt, stop;

	stop = 0;
	cnt = 0;
	tq->dispatch = 1;
	tq->switch_on = (!tq->switch_on);

	curr_tm = nd_get_ts();
	begin_tm = curr_tm;

	if (tq->wheel) {
		nd_wheel_update_baseval(tq->wheel, expire_tm);
	}

	/// 如果@tq->wheel 或者 @tq->heap有大量定时器到期, 为避免其中之一长时间
	/// 得不到分派机会，因此需轮换分派
	if (tq->switch_on) {
		if (!stop && tq->wheel) {
			nd_tq_node_t *tmp;
			nd_wheel_item_t *wi;	
			while ((wi = nd_wheel_next_expire(tq->wheel))) {
				nd_wheel_remove(tq->wheel, wi);
				tmp = nd_container_of(wi, nd_tq_node_t, wnode);
				tmp->in_wheel = 0;
				tmp->handle_timer_out(tmp, curr_tm);
				tq->total_disp_cnt++;
				cnt++;

				if (cnt % 16 == 15) curr_tm = nd_get_ts();

				if ((limited_cnt > 0 && cnt >= limited_cnt) ||
					(limited_tm > 0 && curr_tm - begin_tm > limited_tm)) {
					stop = 1;
					break;
				}
			}
		}

		if (!stop) {
			node = nd_min_heap_first(tq->heap);
			while (node) {
				if ((nd_uint64_t)node->key <= expire_tm) {
					nd_tq_node_t *tmp;
					node = nd_min_heap_remove_first(tq->heap);
					node->id = -1;
					tmp = nd_container_of(node, nd_tq_node_t, node);
					tmp->handle_timer_out(tmp, curr_tm);
					tq->total_disp_cnt++;
					cnt++;
					node = nd_min_heap_first(tq->heap);
				}
				else {
					break;
				}

				if (cnt % 16 == 15) curr_tm = nd_get_ts();

				if ((limited_cnt > 0 && cnt >= limited_cnt) ||
					(limited_tm > 0 && curr_tm - begin_tm > limited_tm)) {
					stop = 1;
					break;
				}
			}
		}
	}
	else {
		if (!stop) {
			node = nd_min_heap_first(tq->heap);
			while (node) {
				if ((nd_uint64_t)node->key <= expire_tm) {
					nd_tq_node_t *tmp;
					node = nd_min_heap_remove_first(tq->heap);
					node->id = -1;
					tmp = nd_container_of(node, nd_tq_node_t, node);
					tmp->handle_timer_out(tmp, curr_tm);
					tq->total_disp_cnt++;
					cnt++;
					node = nd_min_heap_first(tq->heap);
				}
				else {
					break;
				}

				if (cnt % 16 == 15) curr_tm = nd_get_ts();

				if ((limited_cnt > 0 && cnt >= limited_cnt) ||
					(limited_tm > 0 && curr_tm - begin_tm > limited_tm)) {
					stop = 1;
					break;
				}
			}
		}

		if (!stop && tq->wheel) {
			nd_tq_node_t *tmp;
			nd_wheel_item_t *wi;
			while ((wi = nd_wheel_next_expire(tq->wheel))) {
				nd_wheel_remove(tq->wheel, wi);
				tmp = nd_container_of(wi, nd_tq_node_t, wnode);
				tmp->in_wheel = 0;
				tmp->handle_timer_out(tmp, curr_tm);
				tq->total_disp_cnt++;
				cnt++;

				if (cnt % 16 == 15) curr_tm = nd_get_ts();

				if ((limited_cnt > 0 && cnt >= limited_cnt) ||
					(limited_tm > 0 && curr_tm - begin_tm > limited_tm)) {
					stop = 1;
					break;
				}
			}
		}
	}

	while (!nd_queue_is_empty(&tq->wait_list)) {
		nd_queue_t *h = nd_queue_head(&tq->wait_list);
		nd_tq_node_t *qn = nd_container_of(h, nd_tq_node_t, qnode_in_wait);
		nd_queue_remove(h);
		qn->in_wait_lst = 0;

		if (tq->wheel) {
			if (0 == nd_wheel_insert(tq->wheel, &qn->wnode, qn->node.key)) {
				qn->in_wheel = 1;
			}
		}

		if (!qn->in_wheel) {
			nd_min_heap_insert(tq->heap, &qn->node);
		}
	}

	tq->dispatch = 0;

	if (tq->wheel) {
		nd_wheel_update_baseval(tq->wheel, curr_tm);
	}
}

nd_err_t
nd_timer_que_schedule(nd_timer_que_t *tq, nd_tq_node_t *node, nd_uint64_t new_tm)
{
	if (node->in_wait_lst)
		return ND_RET_OK;

	if (tq->wheel && node->in_wheel) {
		return ND_RET_OK;
	}

	if (node->node.id != -1)
		return ND_RET_OK;

	node->node.key = new_tm;

	if (tq->dispatch) {
		node->in_wait_lst = 1;
		nd_queue_insert_tail(&tq->wait_list, &node->qnode_in_wait);
		return ND_RET_OK;
	}
	else {
		if (tq->wheel) {
			if (0 == nd_wheel_insert(tq->wheel, &node->wnode, node->node.key)) {
				node->in_wheel = 1;
				return ND_RET_OK;
			}
		}
		return nd_min_heap_insert(tq->heap, &node->node);
	}
}

nd_err_t
nd_timer_que_update_schedule(nd_timer_que_t *tq, nd_tq_node_t *node, nd_uint64_t new_tm)
{
	nd_uint64_t old = node->node.key;

	node->node.key = new_tm;

	if (node->in_wait_lst) {	
		return ND_RET_OK;
	}

	if (tq->wheel && node->in_wheel) {
		if (new_tm != old) {
			nd_wheel_remove(tq->wheel, &node->wnode);
			node->in_wheel = 0;
		}
		else
			return ND_RET_OK;
	}

	if (node->node.id != -1) {
		if (new_tm != old) {
			nd_min_heap_remove(tq->heap, &node->node);
			return nd_min_heap_insert(tq->heap, &node->node);
		}
		else
			return ND_RET_OK;
	}

	if (tq->dispatch) {
		node->in_wait_lst = 1;
		nd_queue_insert_tail(&tq->wait_list, &node->qnode_in_wait);
		return ND_RET_OK;
	}
	else {
		if (tq->wheel) {
			if (0 == nd_wheel_insert(tq->wheel, &node->wnode, node->node.key)) {
				node->in_wheel = 1;
				return ND_RET_OK;
			}
		}
		return nd_min_heap_insert(tq->heap, &node->node);
	}

	return ND_RET_ERROR;
}

void
nd_timer_que_remove(nd_timer_que_t *tq, nd_tq_node_t *node)
{
	if (!node)
		return;

	if (node->in_wait_lst) {
		nd_assert(node->node.id == -1);
		nd_assert(!node->in_wheel);

		nd_queue_remove(&node->qnode_in_wait);
		node->in_wait_lst = 0;
	}
	else {
		if (tq->wheel && node->in_wheel) {
			nd_wheel_remove(tq->wheel, &node->wnode);
			node->in_wheel = 0;
			return;
		}

		if (node->node.id != -1)
			nd_min_heap_remove(tq->heap, &node->node);
	}
}