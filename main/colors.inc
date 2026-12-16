// Adapted from slambert #69. Keep the released dd_layer ABI.
#define COLOR_HEX_LEN 8 // "#rrggbb" plus the terminator

static void color_to_hex(dd_key_color_t color, char *out)
{
	snprintf(out, COLOR_HEX_LEN, "#%02x%02x%02x", color.r, color.g, color.b);
}

static int hex_digit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/**
 * @brief Parse "#rrggbb" or "rrggbb" into a colour
 *
 * @return true if the whole string was a valid colour, false otherwise. On
 *         false the colour is left alone, so a caller can seed it with the
 *         current value and simply ignore a malformed or absent field.
 */
static bool hex_to_color(const char *hex, dd_key_color_t *color)
{
	uint8_t out[3] = {0, 0, 0};

	if (hex == NULL)
		return false;
	if (*hex == '#')
		hex++;

	for (int i = 0; i < 6; i++)
	{
		int digit = hex_digit(hex[i]);

		if (digit < 0)
			return false;

		if (i & 1)
			out[i / 2] |= digit;
		else
			out[i / 2] = digit << 4;
	}

	if (hex[6] != '\0')
		return false;

	color->r = out[0];
	color->g = out[1];
	color->b = out[2];
	return true;
}

/**
 * @brief Read the colours for one layer out of a request payload
 *
 * Both fields are optional: a client that does not know about colours leaves
 * whatever the layer already had. "layer_color" is a top level "#rrggbb", and
 * each key in row0..row3 may carry its own "color".
 */
static void fill_layer_colors(cJSON *payload, dd_palette *layer)
{
	cJSON *layer_color = cJSON_GetObjectItem(payload, "layer_color");

	if (cJSON_IsString(layer_color))
	{
		hex_to_color(layer_color->valuestring, &layer->layer_color);
	}

	for (int row = 0; row < ROWS; row++)
	{
		char row_name[6];
		cJSON *row_array;
		cJSON *key;
		int col = 0;

		snprintf(row_name, sizeof(row_name), "row%d", row);
		row_array = cJSON_GetObjectItemCaseSensitive(payload, row_name);

		cJSON_ArrayForEach(key, row_array)
		{
			cJSON *color;

			if (col >= COLS)
				break;

			color = cJSON_GetObjectItem(key, "color");
			if (cJSON_IsString(color))
			{
				hex_to_color(color->valuestring, &layer->key_map_colors[row][col]);
			}
			col++;
		}
	}

	}
