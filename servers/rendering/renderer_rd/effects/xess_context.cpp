#ifdef D3D12_ENABLED

#include "xess_context.h"

#include "drivers/d3d12/rendering_device_driver_d3d12.h"
#include "core/io/marshalls.h"
#include "core/os/os.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_device.h"

#include <xess/xess_d3d12.h>
#include <cfloat>
#include <windows.h>

using namespace RendererRD;

class XeSSLibrary {
public:
	typedef xess_result_t (*DestroyContextFn)(xess_context_handle_t);
	typedef xess_result_t (*D3D12CreateContextFn)(ID3D12Device *, xess_context_handle_t *);
	typedef xess_result_t (*D3D12InitFn)(xess_context_handle_t, const xess_d3d12_init_params_t *);
	typedef xess_result_t (*SetJitterScaleFn)(xess_context_handle_t, float, float);
	typedef xess_result_t (*SetVelocityScaleFn)(xess_context_handle_t, float, float);
	typedef xess_result_t (*SetLoggingCallbackFn)(xess_context_handle_t, xess_logging_level_t, xess_app_log_callback_t);
	typedef xess_result_t (*D3D12ExecuteFn)(xess_context_handle_t, ID3D12GraphicsCommandList *, const xess_d3d12_execute_params_t *);
	typedef xess_result_t (*GetVersionFn)(xess_version_t *);
	typedef xess_result_t (*GetIntelXeFXVersionFn)(xess_context_handle_t, xess_version_t *);
	typedef xess_result_t (*GetOptimalInputResolutionFn)(xess_context_handle_t, const xess_2d_t *, xess_quality_settings_t, xess_2d_t *, xess_2d_t *, xess_2d_t *);

private:
	HMODULE xell_module = nullptr;
	HMODULE xess_module = nullptr;
	bool initialized = false;
	bool available = false;
	String xell_loaded_path;
	String xess_loaded_path;

public:
	DestroyContextFn destroy_context = nullptr;
	D3D12CreateContextFn d3d12_create_context = nullptr;
	D3D12InitFn d3d12_init = nullptr;
	SetJitterScaleFn set_jitter_scale = nullptr;
	SetVelocityScaleFn set_velocity_scale = nullptr;
	SetLoggingCallbackFn set_logging_callback = nullptr;
	D3D12ExecuteFn d3d12_execute = nullptr;
	GetVersionFn get_version = nullptr;
	GetIntelXeFXVersionFn get_intel_xefx_version = nullptr;
	GetOptimalInputResolutionFn get_optimal_input_resolution = nullptr;

	bool ensure_loaded(String *r_error = nullptr) {
		if (initialized) {
			if (!available && r_error != nullptr && r_error->is_empty()) {
				*r_error = "XeSS runtime is not available.";
			}
			return available;
		}

		initialized = true;

		const String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
		const String xess_filename = "libxess.dll";
		const String xell_filename = "libxell.dll";
		const String candidate_dirs[2] = {
			exe_dir,
			exe_dir.path_join("..").path_join("thirdparty").path_join("xess").path_join("bin"),
		};

		for (const String &dir : candidate_dirs) {
			const String xell_path = dir.path_join(xell_filename);
			xell_module = LoadLibraryW((LPCWSTR)xell_path.utf16().get_data());
			if (xell_module != nullptr) {
				xell_loaded_path = xell_path;
				break;
			}
		}

		for (const String &dir : candidate_dirs) {
			const String xess_path = dir.path_join(xess_filename);
			xess_module = LoadLibraryW((LPCWSTR)xess_path.utf16().get_data());
			if (xess_module != nullptr) {
				xess_loaded_path = xess_path;
				break;
			}
		}

		if (xess_module == nullptr) {
			if (r_error != nullptr) {
				*r_error = "Failed to load libxess.dll. Place libxess.dll and libxell.dll next to the editor binary or keep the source-tree SDK layout.";
			}
			return false;
		}

		destroy_context = (DestroyContextFn)(void *)GetProcAddress(xess_module, "xessDestroyContext");
		d3d12_create_context = (D3D12CreateContextFn)(void *)GetProcAddress(xess_module, "xessD3D12CreateContext");
		d3d12_init = (D3D12InitFn)(void *)GetProcAddress(xess_module, "xessD3D12Init");
		set_jitter_scale = (SetJitterScaleFn)(void *)GetProcAddress(xess_module, "xessSetJitterScale");
		set_velocity_scale = (SetVelocityScaleFn)(void *)GetProcAddress(xess_module, "xessSetVelocityScale");
		set_logging_callback = (SetLoggingCallbackFn)(void *)GetProcAddress(xess_module, "xessSetLoggingCallback");
		d3d12_execute = (D3D12ExecuteFn)(void *)GetProcAddress(xess_module, "xessD3D12Execute");
		get_version = (GetVersionFn)(void *)GetProcAddress(xess_module, "xessGetVersion");
		get_intel_xefx_version = (GetIntelXeFXVersionFn)(void *)GetProcAddress(xess_module, "xessGetIntelXeFXVersion");
		get_optimal_input_resolution = (GetOptimalInputResolutionFn)(void *)GetProcAddress(xess_module, "xessGetOptimalInputResolution");

		available = destroy_context != nullptr &&
				d3d12_create_context != nullptr &&
				d3d12_init != nullptr &&
				set_jitter_scale != nullptr &&
				set_velocity_scale != nullptr &&
				set_logging_callback != nullptr &&
				d3d12_execute != nullptr;

		if (!available) {
			if (r_error != nullptr) {
				*r_error = "XeSS DLL loaded, but one or more required entry points were not found.";
			}
			FreeLibrary(xess_module);
			xess_module = nullptr;
			xess_loaded_path = String();
			if (xell_module != nullptr) {
				FreeLibrary(xell_module);
				xell_module = nullptr;
				xell_loaded_path = String();
			}
		} else {
			const String xell_path_for_print = xell_loaded_path.is_empty() ? String("<not loaded>") : xell_loaded_path;
			print_line(vformat("XeSS runtime loaded. xess=%s, xell=%s", xess_loaded_path, xell_path_for_print));
		}

		return available;
	}

	const String &get_xess_loaded_path() const {
		return xess_loaded_path;
	}

	const String &get_xell_loaded_path() const {
		return xell_loaded_path;
	}

	static XeSSLibrary &get_singleton() {
		static XeSSLibrary singleton;
		return singleton;
	}
};

static bool _xess_try_get_env_bool(const char *p_name, bool &r_value) {
	if (!OS::get_singleton()->has_environment(p_name)) {
		return false;
	}

	const String value = OS::get_singleton()->get_environment(p_name).strip_edges().to_lower();
	if (value == "1" || value == "true" || value == "yes" || value == "on") {
		r_value = true;
		return true;
	}
	if (value == "0" || value == "false" || value == "no" || value == "off") {
		r_value = false;
		return true;
	}

	return false;
}

static bool _xess_try_get_env_float(const char *p_name, float &r_value) {
	if (!OS::get_singleton()->has_environment(p_name)) {
		return false;
	}

	r_value = OS::get_singleton()->get_environment(p_name).to_float();
	return true;
}

static String _xess_format_velocity_sample(float p_x, float p_y) {
	return vformat("(%0.5f,%0.5f)", p_x, p_y);
}

static void _xess_log_velocity_texture_stats(const char *p_label, RID p_velocity, const Size2i &p_internal_size, uint32_t p_frame_index, uint32_t p_view_index) {
	RD *rd = RD::get_singleton();
	const RD::TextureFormat velocity_format = rd->texture_get_format(p_velocity);

	if (velocity_format.format != RD::DATA_FORMAT_R16G16_SFLOAT) {
		print_line(vformat(
				"XeSS %s frame=%d view=%d stats skipped: unexpected format=%d size=%dx%d",
				p_label,
				p_frame_index,
				p_view_index,
				int(velocity_format.format),
				velocity_format.width,
				velocity_format.height));
		return;
	}

	Vector<uint8_t> data = rd->texture_get_data(p_velocity, 0);
	if (data.is_empty()) {
		print_line(vformat("XeSS %s frame=%d view=%d stats unavailable: texture_get_data returned empty.", p_label, p_frame_index, p_view_index));
		return;
	}

	const int64_t pixel_count = int64_t(velocity_format.width) * int64_t(velocity_format.height);
	const int64_t expected_size = pixel_count * 4;
	if (data.size() < expected_size) {
		print_line(vformat(
				"XeSS %s frame=%d view=%d stats unavailable: expected at least %d bytes, got %d bytes.",
				p_label,
				p_frame_index,
				p_view_index,
				expected_size,
				data.size()));
		return;
	}

	const uint8_t *read = data.ptr();
	float min_x = FLT_MAX;
	float min_y = FLT_MAX;
	float max_x = -FLT_MAX;
	float max_y = -FLT_MAX;
	double sum_x = 0.0;
	double sum_y = 0.0;
	double sum_len_px = 0.0;
	double max_len_px = 0.0;
	uint32_t non_zero_count = 0;
	const float epsilon = 1e-5f;

	for (int64_t i = 0; i < pixel_count; i++) {
		const int64_t byte_offset = i * 4;
		const float vx = Math::half_to_float(decode_uint16(read + byte_offset + 0));
		const float vy = Math::half_to_float(decode_uint16(read + byte_offset + 2));

		min_x = MIN(min_x, vx);
		min_y = MIN(min_y, vy);
		max_x = MAX(max_x, vx);
		max_y = MAX(max_y, vy);
		sum_x += vx;
		sum_y += vy;

		const double vx_px = double(vx) * double(p_internal_size.x);
		const double vy_px = double(vy) * double(p_internal_size.y);
		const double len_px = Math::sqrt(vx_px * vx_px + vy_px * vy_px);
		sum_len_px += len_px;
		max_len_px = MAX(max_len_px, len_px);

		if (Math::abs(vx) > epsilon || Math::abs(vy) > epsilon) {
			non_zero_count++;
		}
	}

	auto sample_velocity = [&](float p_u, float p_v) {
		const int sample_max_x = MAX(int(velocity_format.width) - 1, 0);
		const int sample_max_y = MAX(int(velocity_format.height) - 1, 0);
		const int x = CLAMP(int(Math::round(sample_max_x * p_u)), 0, sample_max_x);
		const int y = CLAMP(int(Math::round(sample_max_y * p_v)), 0, sample_max_y);
		const int64_t byte_offset = (int64_t(y) * int64_t(velocity_format.width) + int64_t(x)) * 4;
		return Vector2(
				Math::half_to_float(decode_uint16(read + byte_offset + 0)),
				Math::half_to_float(decode_uint16(read + byte_offset + 2)));
	};

	const Vector2 sample_center = sample_velocity(0.5f, 0.5f);
	const Vector2 sample_q1 = sample_velocity(0.25f, 0.25f);
	const Vector2 sample_q2 = sample_velocity(0.75f, 0.25f);
	const Vector2 sample_q3 = sample_velocity(0.25f, 0.75f);
	const Vector2 sample_q4 = sample_velocity(0.75f, 0.75f);

	print_line(vformat(
			"XeSS %s frame=%d view=%d stats nz=%0.2f%% uv_min=(%0.5f,%0.5f) uv_max=(%0.5f,%0.5f) uv_avg=(%0.5f,%0.5f) px_len(avg=%0.3f max=%0.3f) samples c=%s q1=%s q2=%s q3=%s q4=%s",
			p_label,
			p_frame_index,
			p_view_index,
			pixel_count > 0 ? (100.0 * double(non_zero_count) / double(pixel_count)) : 0.0,
			min_x,
			min_y,
			max_x,
			max_y,
			pixel_count > 0 ? sum_x / double(pixel_count) : 0.0,
			pixel_count > 0 ? sum_y / double(pixel_count) : 0.0,
			pixel_count > 0 ? sum_len_px / double(pixel_count) : 0.0,
			max_len_px,
			_xess_format_velocity_sample(sample_center.x, sample_center.y),
			_xess_format_velocity_sample(sample_q1.x, sample_q1.y),
			_xess_format_velocity_sample(sample_q2.x, sample_q2.y),
			_xess_format_velocity_sample(sample_q3.x, sample_q3.y),
			_xess_format_velocity_sample(sample_q4.x, sample_q4.y)));
}

static void _xess_log_callback(const char *p_message, xess_logging_level_t p_level) {
	const String message = String::utf8(p_message != nullptr ? p_message : "");

	switch (p_level) {
		case XESS_LOGGING_LEVEL_ERROR:
			ERR_PRINT(vformat("XeSS: %s", message));
			break;
		case XESS_LOGGING_LEVEL_WARNING:
			WARN_PRINT(vformat("XeSS: %s", message));
			break;
		case XESS_LOGGING_LEVEL_INFO:
			print_line(vformat("XeSS: %s", message));
			break;
		case XESS_LOGGING_LEVEL_DEBUG:
		default:
			print_verbose(vformat("XeSS: %s", message));
			break;
	}
}

static xess_quality_settings_t _get_xess_quality_setting(const Size2i &p_internal_size, const Size2i &p_target_size) {
	const float scale = MAX((float)p_target_size.x / (float)p_internal_size.x, (float)p_target_size.y / (float)p_internal_size.y);

	if (scale <= 1.15f) {
		return XESS_QUALITY_SETTING_AA;
	}
	if (scale <= 1.40f) {
		return XESS_QUALITY_SETTING_ULTRA_QUALITY;
	}
	if (scale <= 1.60f) {
		return XESS_QUALITY_SETTING_QUALITY;
	}
	if (scale <= 1.85f) {
		return XESS_QUALITY_SETTING_BALANCED;
	}
	if (scale <= 2.65f) {
		return XESS_QUALITY_SETTING_PERFORMANCE;
	}
	return XESS_QUALITY_SETTING_ULTRA_PERFORMANCE;
}

static const char *_get_xess_quality_setting_name(xess_quality_settings_t p_quality) {
	switch (p_quality) {
		case XESS_QUALITY_SETTING_AA:
			return "AA";
		case XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS:
			return "Ultra Quality Plus";
		case XESS_QUALITY_SETTING_ULTRA_QUALITY:
			return "Ultra Quality";
		case XESS_QUALITY_SETTING_QUALITY:
			return "Quality";
		case XESS_QUALITY_SETTING_BALANCED:
			return "Balanced";
		case XESS_QUALITY_SETTING_PERFORMANCE:
			return "Performance";
		case XESS_QUALITY_SETTING_ULTRA_PERFORMANCE:
			return "Ultra Performance";
		default:
			return "Unknown";
	}
}

XeSSContext::~XeSSContext() {
	for (RID &prepared_velocity_texture : prepared_velocity_textures) {
		if (prepared_velocity_texture.is_valid()) {
			RD::get_singleton()->free_rid(prepared_velocity_texture);
			prepared_velocity_texture = RID();
		}
	}

	if (velocity_prepare_pipeline.is_valid()) {
		RD::get_singleton()->free_rid(velocity_prepare_pipeline);
	}
	if (velocity_prepare_shader_version.is_valid()) {
		velocity_prepare_shader.version_free(velocity_prepare_shader_version);
	}

	if (context != nullptr) {
		XeSSLibrary &library = XeSSLibrary::get_singleton();
		if (library.ensure_loaded() && library.destroy_context != nullptr) {
			library.destroy_context(context);
		}
		context = nullptr;
	}
}

Error XeSSContext::initialize(Size2i p_internal_size, Size2i p_target_size) {
	ERR_FAIL_COND_V(context != nullptr, ERR_ALREADY_EXISTS);

	XeSSLibrary &library = XeSSLibrary::get_singleton();
	String load_error;
	ERR_FAIL_COND_V_MSG(!library.ensure_loaded(&load_error), ERR_CANT_CREATE, load_error);

	ID3D12Device *device = reinterpret_cast<ID3D12Device *>(RD::get_singleton()->get_driver_resource(RD::DRIVER_RESOURCE_LOGICAL_DEVICE));
	ERR_FAIL_NULL_V(device, ERR_CANT_CREATE);

	internal_size = p_internal_size;
	target_size = p_target_size;

	Vector<String> modes;
	modes.push_back("");
	velocity_prepare_shader.initialize(modes);
	velocity_prepare_shader_version = velocity_prepare_shader.version_create();
	ERR_FAIL_COND_V_MSG(velocity_prepare_shader_version.is_null(), ERR_CANT_CREATE, "Failed to create XeSS velocity prepare shader version.");
	velocity_prepare_pipeline = RD::get_singleton()->compute_pipeline_create(velocity_prepare_shader.version_get_shader(velocity_prepare_shader_version, 0));
	ERR_FAIL_COND_V_MSG(velocity_prepare_pipeline.is_null(), ERR_CANT_CREATE, "Failed to create XeSS velocity prepare compute pipeline.");

	xess_result_t result = library.d3d12_create_context(device, &context);
	ERR_FAIL_COND_V_MSG(result != XESS_RESULT_SUCCESS, ERR_CANT_CREATE, vformat("xessD3D12CreateContext failed with XeSS error code %d.", int(result)));

	result = library.set_logging_callback(context, XESS_LOGGING_LEVEL_INFO, _xess_log_callback);
	ERR_FAIL_COND_V_MSG(result != XESS_RESULT_SUCCESS, ERR_CANT_CREATE, vformat("xessSetLoggingCallback failed with XeSS error code %d.", int(result)));

	if (library.get_version != nullptr) {
		xess_version_t version = {};
		if (library.get_version(&version) == XESS_RESULT_SUCCESS) {
			print_line(vformat("XeSS SDK version %d.%d.%d", version.major, version.minor, version.patch));
		}
	}

	xess_d3d12_init_params_t init_params = {};
	init_params.outputResolution = {
		(uint32_t)target_size.x,
		(uint32_t)target_size.y
	};
	init_params.qualitySetting = _get_xess_quality_setting(internal_size, target_size);
	bool use_ndc_velocity = false;
	_xess_try_get_env_bool("GODOT_XESS_USE_NDC_VELOCITY", use_ndc_velocity);
	init_params.initFlags = XESS_INIT_FLAG_INVERTED_DEPTH | (use_ndc_velocity ? XESS_INIT_FLAG_USE_NDC_VELOCITY : 0);
	_xess_try_get_env_bool("GODOT_XESS_LOG_VELOCITY", velocity_debug_enabled);

	if (library.get_optimal_input_resolution != nullptr) {
		xess_2d_t output_resolution = {
			(uint32_t)target_size.x,
			(uint32_t)target_size.y
		};
		xess_2d_t optimal_input_resolution = {};
		xess_2d_t min_input_resolution = {};
		xess_2d_t max_input_resolution = {};
		result = library.get_optimal_input_resolution(context, &output_resolution, init_params.qualitySetting, &optimal_input_resolution, &min_input_resolution, &max_input_resolution);
		ERR_FAIL_COND_V_MSG(result != XESS_RESULT_SUCCESS, ERR_CANT_CREATE, vformat("xessGetOptimalInputResolution failed with XeSS error code %d.", int(result)));

		print_line(vformat(
				"XeSS input resolution range. quality=%s optimal=%dx%d min=%dx%d max=%dx%d actual=%dx%d",
				_get_xess_quality_setting_name(init_params.qualitySetting),
				int(optimal_input_resolution.x),
				int(optimal_input_resolution.y),
				int(min_input_resolution.x),
				int(min_input_resolution.y),
				int(max_input_resolution.x),
				int(max_input_resolution.y),
				internal_size.x,
				internal_size.y));

		if (internal_size.x < int(min_input_resolution.x) || internal_size.y < int(min_input_resolution.y) || internal_size.x > int(max_input_resolution.x) || internal_size.y > int(max_input_resolution.y)) {
			library.destroy_context(context);
			context = nullptr;
			ERR_FAIL_V_MSG(
					ERR_CANT_CREATE,
					vformat("XeSS input resolution %dx%d is outside the supported range for %s at %dx%d output. Supported range is %dx%d to %dx%d.",
							internal_size.x,
							internal_size.y,
							_get_xess_quality_setting_name(init_params.qualitySetting),
							target_size.x,
							target_size.y,
							int(min_input_resolution.x),
							int(min_input_resolution.y),
							int(max_input_resolution.x),
							int(max_input_resolution.y)));
		}
	}

	result = library.d3d12_init(context, &init_params);
	if (result != XESS_RESULT_SUCCESS) {
		library.destroy_context(context);
		context = nullptr;
		ERR_FAIL_V_MSG(ERR_CANT_CREATE, vformat("xessD3D12Init failed with XeSS error code %d.", int(result)));
	}

	// Godot's low-resolution velocity buffer is authored at input resolution.
	// XeSS expects low-res motion vectors in the input-sized texture, with the
	// values scaled into pixel units. Default to the pixel-space path and scale by
	// the internal resolution; keep env overrides available for sign/NDC testing.
	float velocity_scale_x = use_ndc_velocity ? 2.0f : float(internal_size.x);
	float velocity_scale_y = use_ndc_velocity ? -2.0f : float(internal_size.y);
	_xess_try_get_env_float("GODOT_XESS_VELOCITY_SCALE_X", velocity_scale_x);
	_xess_try_get_env_float("GODOT_XESS_VELOCITY_SCALE_Y", velocity_scale_y);
	result = library.set_velocity_scale(context, velocity_scale_x, velocity_scale_y);
	if (result != XESS_RESULT_SUCCESS) {
		library.destroy_context(context);
		context = nullptr;
		ERR_FAIL_V_MSG(ERR_CANT_CREATE, vformat("xessSetVelocityScale failed with XeSS error code %d.", int(result)));
	}

	float jitter_scale_x = 1.0f;
	float jitter_scale_y = 1.0f;
	const bool has_jitter_scale_x = _xess_try_get_env_float("GODOT_XESS_JITTER_SCALE_X", jitter_scale_x);
	const bool has_jitter_scale_y = _xess_try_get_env_float("GODOT_XESS_JITTER_SCALE_Y", jitter_scale_y);
	if (has_jitter_scale_x || has_jitter_scale_y) {
		result = library.set_jitter_scale(context, jitter_scale_x, jitter_scale_y);
		if (result != XESS_RESULT_SUCCESS) {
			library.destroy_context(context);
			context = nullptr;
			ERR_FAIL_V_MSG(ERR_CANT_CREATE, vformat("xessSetJitterScale failed with XeSS error code %d.", int(result)));
		}
	}

	if (library.get_intel_xefx_version != nullptr) {
		xess_version_t intel_version = {};
		if (library.get_intel_xefx_version(context, &intel_version) == XESS_RESULT_SUCCESS) {
			print_line(vformat("XeSS Intel XeFX runtime version %d.%d.%d", intel_version.major, intel_version.minor, intel_version.patch));
		}
	}

	print_line(vformat(
			"XeSS context initialized. internal=%dx%d target=%dx%d quality=%d flags=0x%X velocity_scale=(%f, %f) jitter_scale=(%f, %f)",
			internal_size.x,
			internal_size.y,
			target_size.x,
			target_size.y,
			int(init_params.qualitySetting),
			init_params.initFlags,
			velocity_scale_x,
			velocity_scale_y,
			jitter_scale_x,
			jitter_scale_y));

	return OK;
}

RID XeSSContext::_get_prepared_velocity_texture(uint32_t p_view_index) {
	while (prepared_velocity_textures.size() <= int(p_view_index)) {
		prepared_velocity_textures.push_back(RID());
	}

	if (prepared_velocity_textures[p_view_index].is_valid()) {
		return prepared_velocity_textures[p_view_index];
	}

	RD::TextureFormat tf;
	tf.texture_type = RD::TEXTURE_TYPE_2D;
	tf.format = RD::DATA_FORMAT_R16G16_SFLOAT;
	tf.width = internal_size.x;
	tf.height = internal_size.y;
	tf.depth = 1;
	tf.array_layers = 1;
	tf.mipmaps = 1;
	tf.samples = RD::TEXTURE_SAMPLES_1;
	tf.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT;

	prepared_velocity_textures.write[p_view_index] = RD::get_singleton()->texture_create(tf, RD::TextureView());
	return prepared_velocity_textures[p_view_index];
}

RID XeSSContext::_prepare_velocity_texture(RID p_source_velocity, RID p_depth, const Projection &p_reprojection, uint32_t p_view_index) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	ERR_FAIL_NULL_V(material_storage, p_source_velocity);

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL_V(uniform_set_cache, p_source_velocity);

	const RID prepared_velocity = _get_prepared_velocity_texture(p_view_index);
	ERR_FAIL_COND_V(prepared_velocity.is_null(), p_source_velocity);

	struct PushConstant {
		float reprojection_matrix[16];
		float resolution[2];
		uint32_t pad[2];
	} push_constant = {};

	push_constant.resolution[0] = internal_size.x;
	push_constant.resolution[1] = internal_size.y;
	RendererRD::MaterialStorage::store_camera(p_reprojection, push_constant.reprojection_matrix);

	RID default_sampler = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RD::Uniform u_velocity(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ default_sampler, p_source_velocity }));
	RD::Uniform u_depth(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>({ default_sampler, p_depth }));
	RD::Uniform u_output(RD::UNIFORM_TYPE_IMAGE, 2, prepared_velocity);

	RID shader = velocity_prepare_shader.version_get_shader(velocity_prepare_shader_version, 0);
	ERR_FAIL_COND_V(shader.is_null(), p_source_velocity);

	RD::get_singleton()->draw_command_begin_label("XeSS Velocity Prepare");
	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, velocity_prepare_pipeline);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_velocity, u_depth, u_output), 0);
	RD::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
	RD::get_singleton()->compute_list_dispatch_threads(compute_list, internal_size.x, internal_size.y, 1);
	RD::get_singleton()->compute_list_end();
	RD::get_singleton()->draw_command_end_label();

	return prepared_velocity;
}

void XeSSContext::dispatch(const DispatchParameters &p_params) {
	ERR_FAIL_NULL(context);

	if (velocity_debug_enabled && !first_dispatch_logged) {
		first_dispatch_logged = true;

		const RD::TextureFormat color_format = RD::get_singleton()->texture_get_format(p_params.color);
		const RD::TextureFormat depth_format = RD::get_singleton()->texture_get_format(p_params.depth);
		const RD::TextureFormat velocity_format = RD::get_singleton()->texture_get_format(p_params.velocity);
		const RD::TextureFormat output_format = RD::get_singleton()->texture_get_format(p_params.output);

		print_line(vformat(
				"XeSS first dispatch. exec_jitter=(%f, %f) reset=%s color=format:%d size:%dx%d depth=format:%d size:%dx%d velocity=format:%d size:%dx%d output=format:%d size:%dx%d",
				p_params.jitter_offset.x,
				p_params.jitter_offset.y,
				p_params.reset ? "true" : "false",
				int(color_format.format),
				color_format.width,
				color_format.height,
				int(depth_format.format),
				depth_format.width,
				depth_format.height,
				int(velocity_format.format),
				velocity_format.width,
				velocity_format.height,
				int(output_format.format),
				output_format.width,
				output_format.height));
	}

	RID velocity_for_xess = _prepare_velocity_texture(p_params.velocity, p_params.depth, p_params.reprojection, p_params.view_index);

	if (velocity_debug_enabled && velocity_debug_log_count < 8) {
		velocity_debug_log_count++;
		_xess_log_velocity_texture_stats("source_velocity", p_params.velocity, internal_size, velocity_debug_log_count, p_params.view_index);
		_xess_log_velocity_texture_stats("prepared_velocity", velocity_for_xess, internal_size, velocity_debug_log_count, p_params.view_index);
	}

	CallbackArgs *userdata = args_allocator.alloc();
	userdata->owner = this;
	userdata->context = context;
	userdata->color_texture_id = RDD::TextureID(RD::get_singleton()->get_driver_resource_id(RD::DRIVER_RESOURCE_TEXTURE, p_params.color));
	userdata->depth_texture_id = RDD::TextureID(RD::get_singleton()->get_driver_resource_id(RD::DRIVER_RESOURCE_TEXTURE, p_params.depth));
	userdata->velocity_texture_id = RDD::TextureID(RD::get_singleton()->get_driver_resource_id(RD::DRIVER_RESOURCE_TEXTURE, velocity_for_xess));
	userdata->output_texture_id = RDD::TextureID(RD::get_singleton()->get_driver_resource_id(RD::DRIVER_RESOURCE_TEXTURE, p_params.output));
	userdata->color_resource = (void *)RD::get_singleton()->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE, p_params.color);
	userdata->depth_resource = (void *)RD::get_singleton()->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE, p_params.depth);
	userdata->velocity_resource = (void *)RD::get_singleton()->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE, velocity_for_xess);
	userdata->output_resource = (void *)RD::get_singleton()->get_driver_resource(RD::DRIVER_RESOURCE_TEXTURE, p_params.output);
	userdata->jitter_offset = p_params.jitter_offset;
	userdata->input_size = internal_size;
	userdata->reset = p_params.reset;

	// XeSS reads color/depth/velocity as SRVs and writes the final image into the same upscaled
	// texture consumed later by post-processing and tonemapping.
	RD::CallbackResource res[4] = {
		{ .rid = p_params.color, .usage = RD::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = p_params.depth, .usage = RD::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = velocity_for_xess, .usage = RD::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE },
		{ .rid = p_params.output, .usage = RD::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE },
	};
	RD::get_singleton()->driver_callback_add((RDD::DriverCallback)XeSSContext::callback, userdata, VectorView<RD::CallbackResource>(res, 4));
}

void XeSSContext::callback(RDD *p_driver, RDD::CommandBufferID p_command_buffer, CallbackArgs *p_userdata) {
	XeSSLibrary &library = XeSSLibrary::get_singleton();
	if (!library.ensure_loaded()) {
		CallbackArgs::free(&p_userdata);
		ERR_FAIL_MSG("XeSS runtime was unloaded before dispatch.");
	}

	RenderingDeviceDriverD3D12 *driver = static_cast<RenderingDeviceDriverD3D12 *>(p_driver);
	ID3D12GraphicsCommandList *command_list = driver->command_buffer_get_graphics_command_list(p_command_buffer);
	if (command_list == nullptr) {
		CallbackArgs::free(&p_userdata);
		ERR_FAIL_MSG("Failed to acquire the current D3D12 command list for XeSS.");
	}

	ID3D12Resource *color_resource = reinterpret_cast<ID3D12Resource *>(p_userdata->color_resource);
	ID3D12Resource *depth_resource = reinterpret_cast<ID3D12Resource *>(p_userdata->depth_resource);
	ID3D12Resource *velocity_resource = reinterpret_cast<ID3D12Resource *>(p_userdata->velocity_resource);
	ID3D12Resource *output_resource = reinterpret_cast<ID3D12Resource *>(p_userdata->output_resource);

	// The command list belongs to Godot's active render graph submission. The callback resource usages
	// declared in dispatch() tell the render graph how to transition these textures before and after
	// this callback. Record XeSS commands into the current list, but never close or submit it here.

	xess_d3d12_execute_params_t exec_params = {};
	exec_params.pColorTexture = color_resource;
	exec_params.pVelocityTexture = velocity_resource;
	exec_params.pDepthTexture = depth_resource;
	exec_params.pOutputTexture = output_resource;
	exec_params.jitterOffsetX = p_userdata->jitter_offset.x;
	exec_params.jitterOffsetY = p_userdata->jitter_offset.y;
	exec_params.exposureScale = 1.0f;
	exec_params.resetHistory = p_userdata->reset;
	exec_params.inputWidth = p_userdata->input_size.x;
	exec_params.inputHeight = p_userdata->input_size.y;

	xess_result_t result = library.d3d12_execute(p_userdata->context, command_list, &exec_params);

	if (result != XESS_RESULT_SUCCESS) {
		CallbackArgs::free(&p_userdata);
		ERR_FAIL_MSG(vformat("xessD3D12Execute failed with XeSS error code %d.", int(result)));
	}

	if (!p_userdata->owner->first_execute_logged) {
		if (!p_userdata->owner->velocity_debug_enabled) {
			p_userdata->owner->first_execute_logged = true;
		}
	}

	if (p_userdata->owner->velocity_debug_enabled && !p_userdata->owner->first_execute_logged) {
		p_userdata->owner->first_execute_logged = true;
		print_line(vformat(
				"XeSS first execute completed. jitter=(%f, %f) input=%dx%d reset=%s barriers=%s",
				exec_params.jitterOffsetX,
				exec_params.jitterOffsetY,
				exec_params.inputWidth,
				exec_params.inputHeight,
				exec_params.resetHistory ? "true" : "false",
				driver->api_trait_get(RDD::API_TRAIT_HONORS_PIPELINE_BARRIERS) ? "enhanced" : "legacy"));
	}

	if (p_userdata->owner->velocity_debug_enabled && p_userdata->owner->execute_log_count < 8) {
		p_userdata->owner->execute_log_count++;
		print_line(vformat(
				"XeSS execute frame=%d reset=%s jitter=(%f, %f)",
				p_userdata->owner->execute_log_count,
				exec_params.resetHistory ? "true" : "false",
				exec_params.jitterOffsetX,
				exec_params.jitterOffsetY));
	}

	driver->command_buffer_invalidate_cached_state(p_command_buffer);

	CallbackArgs::free(&p_userdata);
}

#endif // D3D12_ENABLED
