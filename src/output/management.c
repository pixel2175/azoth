/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"

static void forgetoffmons(void);
static void outputmgrapplyortest(struct wlr_output_configuration_v1 *config, int test);
static void setmonoff(struct wlr_output *wlr_output, int off);

void
forgetoffmons(void)
{
	/* Forget the outputs that were unplugged while off, or they would stay
	 * off when plugged in again */
	char **name, **kept = offmons.data;
	Monitor *m;

	wl_array_for_each(name, &offmons) {
		wl_list_for_each(m, &mons, link)
			if (!strcmp(*name, m->wlr_output->name))
				break;
		if (&m->link != &mons)
			*kept++ = *name;
		else
			free(*name);
	}
	offmons.size = (char *)kept - (char *)offmons.data;
}

char **
monoff(struct wlr_output *wlr_output)
{
	char **name;
	wl_array_for_each(name, &offmons) {
		if (!strcmp(*name, wlr_output->name))
			return name;
	}
	return NULL;
}

void
outputmgrapply(struct wl_listener *listener, void *data)
{
	struct wlr_output_configuration_v1 *config = data;
	outputmgrapplyortest(config, 0);
}

void
outputmgrapplyortest(struct wlr_output_configuration_v1 *config, int test)
{
	/*
	 * Called when a client such as wlr-randr requests a change in output
	 * configuration. This is only one way that the layout can be changed,
	 * so any Monitor information should be updated by updatemons() after an
	 * output_layout.change event, not here.
	 */
	struct wlr_output_configuration_head_v1 *config_head;
	size_t states_len, i;
	struct wlr_output_swapchain_manager swapchain_manager;
	struct wlr_backend_output_state *states =
		wlr_output_configuration_v1_build_state(config, &states_len);
	int ok = 0;

	if (!states) {
		wlr_output_configuration_v1_send_failed(config);
		return;
	}

	/* Outputs that reconnected while off were never modeset, so clients
	 * enabling them without choosing a mode request a 0x0 custom mode */
	for (i = 0; i < states_len; i++) {
		struct wlr_output_state *state = &states[i].base;
		if (state->enabled && state->mode_type == WLR_OUTPUT_STATE_MODE_CUSTOM
				&& !state->custom_mode.width && !state->custom_mode.height)
			wlr_output_state_set_mode(state, wlr_output_preferred_mode(states[i].output));
	}

	wlr_output_swapchain_manager_init(&swapchain_manager, backend);

	ok = wlr_output_swapchain_manager_prepare(&swapchain_manager, states, states_len);
	if (!ok || test)
		goto out;

	for (i = 0; i < states_len; i++) {
		Monitor *m = states[i].output->data;
		struct wlr_scene_output_state_options opts = {
			.swapchain = wlr_output_swapchain_manager_get_swapchain(
					&swapchain_manager, states[i].output),
		};
		if (!(ok = wlr_scene_output_build_state(m->scene_output, &states[i].base, &opts)))
			goto out;
	}

	if (!(ok = wlr_backend_commit(backend, states, states_len)))
		goto out;

	wlr_output_swapchain_manager_apply(&swapchain_manager);

	wl_list_for_each(config_head, &config->heads, link) {
		struct wlr_output *wlr_output = config_head->state.output;
		Monitor *m = wlr_output->data;

		/* Ensure displays previously disabled by wlr-output-power-management-v1
		 * are properly handled*/
		m->asleep = 0;
		setmonoff(wlr_output, !config_head->state.enabled);

		/* Don't move monitors if position wouldn't change. This avoids
		 * wlroots marking the output as manually configured.
		 * wlr_output_layout_add does not like disabled outputs */
		if (config_head->state.enabled
				&& (m->m.x != config_head->state.x || m->m.y != config_head->state.y
					|| !wlr_output_layout_get(output_layout, wlr_output))) {
			wlr_output_layout_add(output_layout, wlr_output,
					config_head->state.x, config_head->state.y);
		}
	}

out:
	wlr_output_swapchain_manager_finish(&swapchain_manager);
	for (i = 0; i < states_len; i++)
		wlr_output_state_finish(&states[i].base);

	free(states);

	if (ok)
		wlr_output_configuration_v1_send_succeeded(config);
	else
		wlr_output_configuration_v1_send_failed(config);
	wlr_output_configuration_v1_destroy(config);

	/* https://codeberg.org/dwl/dwl/issues/577 */
	updatemons(NULL, NULL);
}

void
outputmgrtest(struct wl_listener *listener, void *data)
{
	struct wlr_output_configuration_v1 *config = data;
	outputmgrapplyortest(config, 1);
}

void
powermgrsetmode(struct wl_listener *listener, void *data)
{
	struct wlr_output_power_v1_set_mode_event *event = data;
	struct wlr_output_state state = {0};
	Monitor *m = event->output->data;

	if (!m)
		return;

	if (event->mode)
		forgetoffmons();
	m->gamma_lut_changed = 1; /* Reapply gamma LUT when re-enabling the output */
	wlr_output_state_set_enabled(&state, event->mode);
	/* The output was reconnected while off and was never modeset */
	if (event->mode && !m->wlr_output->current_mode)
		wlr_output_state_set_mode(&state, wlr_output_preferred_mode(m->wlr_output));
	setmonoff(m->wlr_output, !event->mode);
	wlr_output_commit_state(m->wlr_output, &state);

	m->asleep = !event->mode;
	updatemons(NULL, NULL);
}

void
setmonoff(struct wlr_output *wlr_output, int off)
{
	char **name = monoff(wlr_output), **last;

	if (off && !name && (name = wl_array_add(&offmons, sizeof(*name)))) {
		if (!(*name = strdup(wlr_output->name)))
			offmons.size -= sizeof(*name);
	} else if (!off && name) {
		free(*name);
		last = (char **)((char *)offmons.data + offmons.size) - 1;
		*name = *last;
		offmons.size -= sizeof(*name);
	}
}
