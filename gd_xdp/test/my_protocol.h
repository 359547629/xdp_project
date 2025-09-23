#ifndef __MY_PROTOCOL_H_20220301__
#define __MY_PROTOCOL_H_20220301__

#include "nd_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HEAD_LEN	(18)
#define HEAD_MAGIC  (0x12345678)

typedef enum
{
	HD_CMD_ECHO = 1,
	HD_CMD_QUERY,
	HD_CMD_SHOT,
}HD_CMD;

#define HD_FLAG_ACK		0x01

typedef struct
{
	nd_uint32_t magic;
	nd_uint32_t len;
	nd_uint32_t ack_len;
	/// @ts: us
	nd_uint32_t ts;
	nd_uint8_t cmd;
	nd_uint8_t flag;
}head_t;

int
hd_cdr_read(head_t *h, char *buf);

int
hd_cdr_write(head_t *h, char *buf);

void
hd_set_ts(char *buf, nd_uint32_t ts);

#define PKT_MAX_SIZE	(16*1024*1024 + HEAD_LEN)
typedef struct
{
	int size;
	int rd_pos;
	int wr_pos;
	char *buf;
}packet_t;

packet_t*
packet_new(int size);

void
packet_free(packet_t *p);

void
packet_recycle(packet_t *p);

int
packet_resize(packet_t *p, int size);

#ifdef __cplusplus
}
#endif
#endif /// __MY_TOOLS_H_20220301__