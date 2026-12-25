#include <math.h>
#include <sml/sml_file.h>
#include <sml/sml_value.h>
#include "decode.h"

int decode_payload(unsigned char *payload, size_t len, const struct config *c,
	struct reading *out, int max)
{
	sml_file *file = sml_file_parse(payload, len);
	int n = 0;
	short i;

	if (!file)
		return -1;
	if (file->messages_len == 0) {
		sml_file_free(file);
		return -1;
	}
	for (i = 0; i < file->messages_len && n < max; i++) {
		sml_message *m = file->messages[i];
		sml_get_list_response *body;
		sml_list *e;

		if (!m->message_body || !m->message_body->tag ||
		    *m->message_body->tag != SML_MESSAGE_GET_LIST_RESPONSE)
			continue;
		body = (sml_get_list_response *)m->message_body->data;
		for (e = body->val_list; e != NULL && n < max; e = e->next) {
			int type, id, scaler;

			if (!e->value || !e->obj_name || e->obj_name->len < OBIS_LEN)
				continue;
			type = e->value->type & SML_TYPE_FIELD;
			if (type != SML_TYPE_INTEGER && type != SML_TYPE_UNSIGNED)
				continue;
			id = config_channel(c, e->obj_name->str);
			if (id < 0)
				continue;
			scaler = e->scaler ? *e->scaler : 0;
			out[n].ch = id;
			out[n].channel_id = c->channels[id].channel_id;
			/* Divide for a negative scaler: 6649 / 10 gives the double 664.9,
			 * but 6649 * 0.1 gives 664.9000000000001. */
			if (scaler < 0)
				out[n].value = sml_value_to_double(e->value) / pow(10, -scaler);
			else
				out[n].value = sml_value_to_double(e->value) * pow(10, scaler);
			for (type = 0; type < OBIS_LEN; type++)
				out[n].obis[type] = e->obj_name->str[type];
			n++;
		}
	}
	sml_file_free(file);
	return n;
}
