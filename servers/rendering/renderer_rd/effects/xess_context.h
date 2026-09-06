#pragma once

#ifdef D3D12_ENABLED

#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/projection.h"
#include "core/templates/paged_allocator.h"
#include "core/templates/rid.h"
#include "servers/rendering/rendering_device_driver.h"
#include "xess_velocity_prepare.h"

#include <xess/xess.h>

namespace RendererRD {

class XeSSContext {
	struct CallbackArgs {
		XeSSContext *owner = nullptr;
		xess_context_handle_t context = nullptr;
		RDD::TextureID color_texture_id;
		RDD::TextureID depth_texture_id;
		RDD::TextureID velocity_texture_id;
		RDD::TextureID output_texture_id;
		void *color_resource = nullptr;
		void *depth_resource = nullptr;
		void *velocity_resource = nullptr;
		void *output_resource = nullptr;
		Vector2 jitter_offset;
		Size2i input_size;
		float exposure_scale = 1.0f;
		bool reset = false;

		static void free(CallbackArgs **p_args) {
			(*p_args)->owner->args_allocator.free(*p_args);
			*p_args = nullptr;
		}
	};

	PagedAllocator<CallbackArgs, true, 16> args_allocator;
	xess_context_handle_t context = nullptr;
	Size2i internal_size;
	Size2i target_size;
	XessVelocityPrepareShaderRD velocity_prepare_shader;
	RID velocity_prepare_shader_version;
	RID velocity_prepare_pipeline;
	Vector<RID> prepared_velocity_textures;
	bool first_dispatch_logged = false;
	bool first_execute_logged = false;
	uint32_t execute_log_count = 0;
	bool velocity_debug_enabled = false;
	uint32_t velocity_debug_log_count = 0;

	void _release_context_resources();
	Error _initialize_context(Size2i p_internal_size, Size2i p_target_size);
	static void callback(RDD *p_driver, RDD::CommandBufferID p_command_buffer, CallbackArgs *p_userdata);
	RID _get_prepared_velocity_texture(uint32_t p_view_index);
	RID _prepare_velocity_texture(RID p_source_velocity, RID p_depth, const Projection &p_reprojection, uint32_t p_view_index);

public:
	struct DispatchParameters {
		RID color;
		RID depth;
		RID velocity;
		RID output;
		Vector2 jitter_offset;
		Projection reprojection;
		uint32_t view_index = 0;
		float exposure_scale = 1.0f;
		bool reset = false;
	};

	XeSSContext() = default;
	~XeSSContext();

	Error initialize(Size2i p_internal_size, Size2i p_target_size);
	void dispatch(const DispatchParameters &p_params);
};

} // namespace RendererRD

#endif // D3D12_ENABLED
