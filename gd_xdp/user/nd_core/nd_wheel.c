#include "nd_wheel.h"
#include "nd_pool.h"

nd_wheel_t*
nd_wheel_create(nd_wheel_param_t *param)
{
	nd_uint_t i;
	nd_wheel_t *w;
	w = nd_calloc(sizeof(nd_wheel_t));
	if (!w) return NULL;

	w->grid_width = param->grid_width;
	w->grid_size = param->grid_size;
	w->grid_length = param->grid_width * param->grid_size;
	w->table = nd_alloc(w->grid_size * sizeof(nd_wheel_entry_t));

	nd_queue_init(&w->posted_que);

	if (!w->table) {
		nd_free(w);
		return NULL;
	}

	for (i = 0; i < w->grid_size; i++) {
		nd_queue_init(&w->table[i].lst);
	}

	return w;
}

void
nd_wheel_destroy(nd_wheel_t *w)
{
	if (!w) return;

	if (w->table) {
		nd_free(w->table);
	}

	nd_free(w);
}

int
nd_wheel_insert(nd_wheel_t *w, nd_wheel_item_t *n, nd_wheel_key_t k)
{
	nd_wheel_key_t d;
	nd_uint_t idx;

	if (k < w->base_val) {
		nd_queue_insert_tail(&w->posted_que, &n->qnode);
		w->total_cnt++;
		return 0;
	}

	d = k - w->base_val;

	if (d >= w->grid_length) return -1;

	if (w->curr_pos == w->grid_size) w->curr_pos = 0;

	idx = w->curr_pos + (nd_uint_t)(d / w->grid_width);

	if (idx >= w->grid_size)
		idx -= w->grid_size;

	nd_queue_insert_tail(&w->table[idx].lst, &n->qnode);
	w->total_cnt++;
	return 0;
}

void
nd_wheel_remove(nd_wheel_t *w, nd_wheel_item_t *n)
{
	nd_assert(w->total_cnt > 0);
	nd_queue_remove(&n->qnode);
	w->total_cnt--;
}

void
nd_wheel_update_baseval(nd_wheel_t *w, nd_wheel_key_t new_base_val)
{
	nd_uint_t i, b;

	if (w->total_cnt == 0 && w->base_val < new_base_val) {
		w->base_val = new_base_val;
		return;
	}

	if (w->base_val + w->grid_width > new_base_val)
		return;

	b = 0;
	if (w->base_val + w->grid_length <= new_base_val)
		b = 1;

	if (w->curr_pos == w->grid_size)
		w->curr_pos = 0;

	for (i = 0; i < w->grid_size; i++) {
		if (w->base_val + w->grid_width > new_base_val) {
			break;
		}

		w->base_val += w->grid_width;

		if (!nd_queue_is_empty(&w->table[w->curr_pos].lst)) {
			nd_queue_merge(&w->posted_que, &w->table[w->curr_pos].lst);
			nd_queue_clear(&w->table[w->curr_pos].lst);
		}

		w->curr_pos++;
		if (w->curr_pos == w->grid_size)
			w->curr_pos = 0;
	}

	/// 
	if (b) {
		w->base_val = new_base_val;
	}
}

nd_wheel_item_t*
nd_wheel_next_wait(nd_wheel_t *w, nd_wheel_key_t max_len)
{
	nd_queue_t *q;
	nd_uint_t i, pos, go_len;

	if (w->total_cnt == 0) return NULL;

	go_len = 0;
	pos = w->curr_pos;
	if (pos == w->grid_size)
		pos = 0;

	for (i = 0; i < w->grid_size; i++) {
		if (!nd_queue_is_empty(&w->table[pos].lst)) {		
			q = nd_queue_head(&w->table[pos].lst);
			return nd_container_of(q, nd_wheel_item_t, qnode);
		}

		go_len += w->grid_width;

		if (max_len != (nd_wheel_key_t)-1 && go_len > max_len) {
			return NULL;
		}

		pos++;
		if (pos == w->grid_size)
			pos = 0;
	}

	return NULL;
}