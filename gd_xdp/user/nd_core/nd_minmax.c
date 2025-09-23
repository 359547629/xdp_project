#include "nd_minmax.h"

void
nd_minmax_reset(nd_minmax_t *mm, nd_minmax_val_t v, nd_minmax_wndlen_t w, minmax_user_data_t *ud)
{
	mm->data[0].val = mm->data[1].val = mm->data[2].val = v;
	mm->data[0].len = mm->data[1].len = mm->data[2].len = w;
	if (ud)
		mm->data[0].user_data = mm->data[1].user_data = mm->data[2].user_data = *ud;
}

void 
nd_minmax_update(nd_minmax_t *mm, nd_minmax_val_t v, nd_minmax_wndlen_t w, minmax_user_data_t *ud)
{
	nd_minmax_wndlen_t delta;

	delta = w - mm->data[2].len;
	if (mm->cmp(v, mm->data[0].val) || delta > mm->max_len) {
		mm->data[0].val = mm->data[1].val = mm->data[2].val = v;
		mm->data[0].len = mm->data[1].len = mm->data[2].len = w;
		if (ud)
			mm->data[0].user_data = mm->data[1].user_data = mm->data[2].user_data = *ud;
		return;
	}

	if (mm->cmp(v, mm->data[1].val)) {
		mm->data[1].val = mm->data[2].val = v;
		mm->data[1].len = mm->data[2].len = w;
		if (ud)
			mm->data[1].user_data = mm->data[2].user_data = *ud;
	}
	else if (mm->cmp(v, mm->data[2].val)) {
		mm->data[2].val = v;
		mm->data[2].len = w;
		if (ud)
			mm->data[2].user_data = *ud;
	}

	delta = w - mm->data[0].len;
	if (delta > mm->max_len) {
		nd_minmax_wndlen_t dt2;
		mm->data[0].val = mm->data[1].val;
		mm->data[0].len = mm->data[1].len;
		mm->data[0].user_data = mm->data[1].user_data;

		mm->data[1].val = mm->data[2].val;
		mm->data[1].len = mm->data[2].len;
		mm->data[1].user_data = mm->data[2].user_data;

		mm->data[2].val = v;
		mm->data[2].len = w;
		if (ud)
			mm->data[2].user_data = *ud;

		dt2 = w - mm->data[0].len;
		if (dt2 > mm->max_len) {
			mm->data[0].val = mm->data[1].val;
			mm->data[0].len = mm->data[1].len;
			mm->data[0].user_data = mm->data[1].user_data;

			mm->data[1].val = mm->data[2].val;
			mm->data[1].len = mm->data[2].len;
			mm->data[1].user_data = mm->data[2].user_data;
		}
		return;
	}

	delta = w - mm->data[1].len;
	if (mm->data[0].len == mm->data[1].len && delta > (mm->max_len >> 2)) {
		mm->data[1].val = mm->data[2].val = v;
		mm->data[1].len = mm->data[2].len = w;
		if (ud)
			mm->data[1].user_data = mm->data[2].user_data = *ud;
		return;
	}

	delta = w - mm->data[2].len;
	if (mm->data[2].len == mm->data[1].len && delta > (mm->max_len >> 1)) {
		mm->data[2].val = v;
		mm->data[2].len = w;
		if (ud)
			mm->data[2].user_data = *ud;
	}
}

int nd_minmax_cmp_max(nd_minmax_val_t d1, nd_minmax_val_t d2)
{
	return d1 >= d2 ? 1 : 0;
}

int nd_minmax_cmp_min(nd_minmax_val_t d1, nd_minmax_val_t d2)
{
	return d1 <= d2 ? 1 : 0;
}