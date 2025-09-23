#include "my_protocol.h"

int
hd_cdr_read(head_t *h, char *buf)
{
	h->magic = ntohl(((nd_uint32_t*)buf)[0]);
	if (h->magic != HEAD_MAGIC)
		return -1;
	h->len = ntohl(((nd_uint32_t*)buf)[1]);
	h->ack_len = ntohl(((nd_uint32_t*)buf)[2]);
	h->ts = ntohl(((nd_uint32_t*)buf)[3]);
	h->cmd = buf[16];
	h->flag = buf[17];
	return 0;
}

int
hd_cdr_write(head_t *h, char *buf)
{
	((nd_uint32_t*)buf)[0] = htonl(HEAD_MAGIC);
	((nd_uint32_t*)buf)[1] = htonl(h->len);
	((nd_uint32_t*)buf)[2] = htonl(h->ack_len);
	((nd_uint32_t*)buf)[3] = htonl(h->ts);
	buf[16] = h->cmd;
	buf[17] = h->flag;
	return 0;
}

void
hd_set_ts(char *buf, nd_uint32_t ts)
{
	((nd_uint32_t*)buf)[3] = htonl(ts);
}

packet_t*
packet_new(int size)
{
	packet_t *p = malloc(sizeof(packet_t));
	if (!p) return NULL;

	memset(p, 0, sizeof(packet_t));

	if (size) {
		p->buf = malloc(size);
		if (!p->buf) {
			free(p);
			return NULL;
		}
		p->size = size;
	}

	return p;
}

void
packet_free(packet_t *p)
{
	if (!p) return;
	if (p->buf) free(p->buf);
	free(p);
}

void
packet_recycle(packet_t *p)
{
	p->rd_pos = p->wr_pos = 0;
}

int
packet_resize(packet_t *p, int size)
{
	if (p->size >= size) return 0;
	if (p->buf) free(p->buf);
	p->buf = malloc(size);
	if (!p->buf) return -1;
	p->size = size;
	return 0;
}