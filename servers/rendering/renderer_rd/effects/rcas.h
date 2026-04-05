#pragma once

#include "servers/rendering/renderer_rd/pipeline_deferred_rd.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr_upscale.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"

namespace RendererRD {

class RCAS {
	enum RCASShaderVariant {
		RCAS_SHADER_VARIANT_NORMAL,
		RCAS_SHADER_VARIANT_FALLBACK,
	};

	struct RCASPushConstant {
		float resolution_width;
		float resolution_height;
		float upscaled_width;
		float upscaled_height;
		float sharpness;
		int pass;
		int pad[2];
	};

	FsrUpscaleShaderRD shader;
	RID shader_version;
	PipelineDeferredRD pipeline;

public:
	RCAS();
	~RCAS();

	void process(Ref<RenderSceneBuffersRD> p_render_buffers, RID p_source_rd_texture, RID p_destination_texture, float p_sharpness);
};

} // namespace RendererRD
