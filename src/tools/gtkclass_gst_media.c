// SPDX-License-Identifier: MIT
#include "gtkclass_wrappers.h"

// ----- GstVideoDecoderClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoDecoder, open, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, close, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, start, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, stop, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, parse, int, (void* decoder, void* frame, void* adapter, int at_eos), "pppi", decoder, frame, adapter, at_eos);
WRAPPER(GstVideoDecoder, set_format, int, (void* decoder, void* state), "pp", decoder, state);
WRAPPER(GstVideoDecoder, reset, int, (void* decoder, int hard), "pi", decoder, hard);
WRAPPER(GstVideoDecoder, finish, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, handle_frame, int, (void* decoder, void* frame), "pp", decoder, frame);
WRAPPER(GstVideoDecoder, sink_event, int, (void* decoder, void* event), "pp", decoder, event);
WRAPPER(GstVideoDecoder, src_event, int, (void* decoder, void* event), "pp", decoder, event);
WRAPPER(GstVideoDecoder, negotiate, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, decide_allocation, int, (void* decoder, void* query), "pp", decoder, query);
WRAPPER(GstVideoDecoder, propose_allocation, int, (void* decoder, void*  query), "pp", decoder, query);
WRAPPER(GstVideoDecoder, flush, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, sink_query, int, (void* decoder, void* query), "pp", decoder, query);
WRAPPER(GstVideoDecoder, src_query, int, (void* decoder, void* query), "pp", decoder, query);
WRAPPER(GstVideoDecoder, getcaps, void*, (void* decoder, void* filter), "pp", decoder, filter);
WRAPPER(GstVideoDecoder, drain, int, (void* decoder), "p", decoder);
WRAPPER(GstVideoDecoder, transform_meta, int, (void* decoder, void* frame, void* meta), "ppp", decoder, frame, meta);
WRAPPER(GstVideoDecoder, handle_missing_data, int, (void* decoder, uint64_t timestamp, uint64_t duration), "pUU", decoder, timestamp, duration);

#define SUPERGO()                       \
    GO(open, iFp);                      \
    GO(close, iFp);                     \
    GO(start, iFp);                     \
    GO(stop, iFp);                      \
    GO(parse, iFpppi);                  \
    GO(set_format, iFpp);               \
    GO(reset, iFpi);                    \
    GO(finish, iFp);                    \
    GO(handle_frame, iFpp);             \
    GO(sink_event, iFpp);               \
    GO(src_event, iFpp);                \
    GO(negotiate, iFp);                 \
    GO(decide_allocation, iFpp);        \
    GO(propose_allocation, iFpp);       \
    GO(flush, iFp);                     \
    GO(sink_query, iFpp);               \
    GO(src_query, iFpp);                \
    GO(getcaps, pFpp);                  \
    GO(drain, iFp);                     \
    GO(transform_meta, iFppp);          \
    GO(handle_missing_data, iFpUU);     \

// wrap (so bridge all calls, just in case)
void wrapGstVideoDecoderClass(my_GstVideoDecoderClass_t* class)
{
    wrapGstElementClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoDecoder (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoDecoderClass(my_GstVideoDecoderClass_t* class)
{
    unwrapGstElementClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoDecoder (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoDecoderClass(my_GstVideoDecoderClass_t* class)
{
    bridgeGstElementClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoDecoder (W, class->A)
    SUPERGO()
    #undef GO
}

#undef SUPERGO

void unwrapGstVideoDecoderInstance(my_GstVideoDecoder_t* class)
{
    unwrapGstElementInstance(&class->parent);
}
// autobridge
void bridgeGstVideoDecoderInstance(my_GstVideoDecoder_t* class)
{
    bridgeGstElementInstance(&class->parent);
}
// ----- GstVideoEncoderClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoEncoder, open, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, close, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, start, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, stop, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, set_format, int, (void* encoder, void* state), "pp", encoder, state);
WRAPPER(GstVideoEncoder, handle_frame, int, (void* encoder, void* frame), "pp", encoder, frame);
WRAPPER(GstVideoEncoder, reset, int, (void* encoder, int hard), "pi", encoder, hard);
WRAPPER(GstVideoEncoder, finish, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, pre_push, int, (void* encoder, void* frame), "pp", encoder, frame);
WRAPPER(GstVideoEncoder, getcaps, void*, (void* encoder, void* filter), "pp", encoder, filter);
WRAPPER(GstVideoEncoder, sink_event, int, (void* encoder, void* event), "pp", encoder, event);
WRAPPER(GstVideoEncoder, src_event, int, (void* encoder, void* event), "pp", encoder, event);
WRAPPER(GstVideoEncoder, negotiate, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, decide_allocation, int, (void* encoder, void* query), "pp", encoder, query);
WRAPPER(GstVideoEncoder, propose_allocation, int, (void* encoder, void*  query), "pp", encoder, query);
WRAPPER(GstVideoEncoder, flush, int, (void* encoder), "p", encoder);
WRAPPER(GstVideoEncoder, sink_query, int, (void* encoder, void* query), "pp", encoder, query);
WRAPPER(GstVideoEncoder, src_query, int, (void* encoder, void* query), "pp", encoder, query);
WRAPPER(GstVideoEncoder, transform_meta, int, (void* encoder, void* frame, void* meta), "ppp", encoder, frame, meta);

#define SUPERGO()                       \
    GO(open, iFp);                      \
    GO(close, iFp);                     \
    GO(start, iFp);                     \
    GO(stop, iFp);                      \
    GO(set_format, iFpp);               \
    GO(handle_frame, iFpp);             \
    GO(reset, iFpi);                    \
    GO(finish, iFp);                    \
    GO(pre_push, iFpp);                 \
    GO(getcaps, pFpp);                  \
    GO(sink_event, iFpp);               \
    GO(src_event, iFpp);                \
    GO(negotiate, iFp);                 \
    GO(decide_allocation, iFpp);        \
    GO(propose_allocation, iFpp);       \
    GO(flush, iFp);                     \
    GO(sink_query, iFpp);               \
    GO(src_query, iFpp);                \
    GO(transform_meta, iFppp);          \

// wrap (so bridge all calls, just in case)
void wrapGstVideoEncoderClass(my_GstVideoEncoderClass_t* class)
{
    wrapGstElementClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoEncoder (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoEncoderClass(my_GstVideoEncoderClass_t* class)
{
    unwrapGstElementClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoEncoder (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoEncoderClass(my_GstVideoEncoderClass_t* class)
{
    bridgeGstElementClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoEncoder (W, class->A)
    SUPERGO()
    #undef GO
}

#undef SUPERGO

void unwrapGstVideoEncoderInstance(my_GstVideoEncoder_t* class)
{
    unwrapGstElementInstance(&class->parent);
}
// autobridge
void bridgeGstVideoEncoderInstance(my_GstVideoEncoder_t* class)
{
    bridgeGstElementInstance(&class->parent);
}
// ----- GstVideoSinkClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoSink, show_frame, int, (void* video_sink, void* buf), "pp", video_sink, buf);
WRAPPER(GstVideoSink, set_info, int, (void* video_sink, void* caps, void* info), "ppp", video_sink, caps, info);

#define SUPERGO()                       \
    GO(show_frame, iFpp);               \
    GO(set_info, iFppp);                \

// wrap (so bridge all calls, just in case)
void wrapGstVideoSinkClass(my_GstVideoSinkClass_t* class)
{
    wrapGstBaseSinkClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoSink (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoSinkClass(my_GstVideoSinkClass_t* class)
{
    unwrapGstBaseSinkClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoSink (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoSinkClass(my_GstVideoSinkClass_t* class)
{
    bridgeGstBaseSinkClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoSink (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstVideoSinkInstance(my_GstVideoSink_t* class)
{
    unwrapGstBaseSinkInstance(&class->parent);
}
// autobridge
void bridgeGstVideoSinkInstance(my_GstVideoSink_t* class)
{
    bridgeGstBaseSinkInstance(&class->parent);
}
// ----- GstGLBaseFilterClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstGLBaseFilter, gl_start, int, (void* filter), "p", filter);
WRAPPER(GstGLBaseFilter, gl_stop, void, (void* filter), "p", filter);
WRAPPER(GstGLBaseFilter, gl_set_caps, int, (void* filter, void* incaps, void* outcaps), "ppp", filter, incaps, outcaps);

#define SUPERGO()                       \
    GO(gl_start, iFp);                  \
    GO(gl_stop, vFp);                   \
    GO(gl_set_caps, iFppp);             \

// wrap (so bridge all calls, just in case)
void wrapGstGLBaseFilterClass(my_GstGLBaseFilterClass_t* class)
{
    wrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstGLBaseFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstGLBaseFilterClass(my_GstGLBaseFilterClass_t* class)
{
    unwrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstGLBaseFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstGLBaseFilterClass(my_GstGLBaseFilterClass_t* class)
{
    bridgeGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstGLBaseFilter (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstGLBaseFilterInstance(my_GstGLBaseFilter_t* class)
{
    unwrapGstBaseTransformInstance(&class->parent);
}
// autobridge
void bridgeGstGLBaseFilterInstance(my_GstGLBaseFilter_t* class)
{
    bridgeGstBaseTransformInstance(&class->parent);
}
// ----- GstGLFilterClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstGLFilter, set_caps, int, (void* filter, void* incaps, void* outcaps), "ppp", filter, incaps, outcaps);
WRAPPER(GstGLFilter, filter, int, (void* filter, void* inbuf, void* outbuf), "ppp", filter, inbuf, outbuf);
WRAPPER(GstGLFilter, filter_texture, int, (void* filter, void* input, void* output), "ppp", filter, input, output);
WRAPPER(GstGLFilter, init_fbo, int, (void* filter), "p", filter);
WRAPPER(GstGLFilter, transform_internal_caps, void*, (void* filter, int direction, void* caps, void* filter_caps), "pipp", filter, direction, caps, filter_caps);

#define SUPERGO()                       \
    GO(set_caps, iFppp);                \
    GO(filter, iFppp);                  \
    GO(filter_texture, iFppp);          \
    GO(init_fbo, iFp);                  \
    GO(transform_internal_caps, pFpipp);\

// wrap (so bridge all calls, just in case)
void wrapGstGLFilterClass(my_GstGLFilterClass_t* class)
{
    wrapGstGLBaseFilterClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstGLFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstGLFilterClass(my_GstGLFilterClass_t* class)
{
    unwrapGstGLBaseFilterClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstGLFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstGLFilterClass(my_GstGLFilterClass_t* class)
{
    bridgeGstGLBaseFilterClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstGLFilter (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstGLFilterInstance(my_GstGLFilter_t* class)
{
    unwrapGstGLBaseFilterInstance(&class->parent);
}
// autobridge
void bridgeGstGLFilterInstance(my_GstGLFilter_t* class)
{
    bridgeGstGLBaseFilterInstance(&class->parent);
}
// ----- GstVideoAggregatorClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoAggregator, update_caps, void*, (void* vagg, void* caps), "pp", vagg, caps);
WRAPPER(GstVideoAggregator, aggregate_frames, int, (void* vagg, void* outbuffer), "pp", vagg, outbuffer);
WRAPPER(GstVideoAggregator, create_output_buffer, int, (void* vagg, void* outbuffer), "pp", vagg, outbuffer);
WRAPPER(GstVideoAggregator, find_best_format, void, (void* vagg, void* downstream_caps, void* best_info, void* at_least_one_alpha), "pppp", vagg, downstream_caps, best_info, at_least_one_alpha);

#define SUPERGO()                       \
    GO(update_caps, pFpp);              \
    GO(aggregate_frames, iFpp);         \
    GO(create_output_buffer, iFpp);     \
    GO(find_best_format, vFpppp);       \

// wrap (so bridge all calls, just in case)
void wrapGstVideoAggregatorClass(my_GstVideoAggregatorClass_t* class)
{
    wrapGstAggregatorClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoAggregator (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoAggregatorClass(my_GstVideoAggregatorClass_t* class)
{
    unwrapGstAggregatorClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoAggregator (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoAggregatorClass(my_GstVideoAggregatorClass_t* class)
{
    bridgeGstAggregatorClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoAggregator (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstVideoAggregatorInstance(my_GstVideoAggregator_t* class)
{
    unwrapGstAggregatorInstance(&class->aggregator);
}
// autobridge
void bridgeGstVideoAggregatorInstance(my_GstVideoAggregator_t* class)
{
    bridgeGstAggregatorInstance(&class->aggregator);
}
// ----- GstVideoAggregatorPadClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoAggregatorPad, update_conversion_info, void, (void* pad), "p", pad);
WRAPPER(GstVideoAggregatorPad, prepare_frame, int, (void* pad, void* vagg, void* buffer, void* prepared_frame), "pppp", pad, vagg, buffer, prepared_frame);
WRAPPER(GstVideoAggregatorPad, clean_frame, void, (void* pad, void* vagg, void* prepared_frame), "ppp", pad, vagg, prepared_frame);
WRAPPER(GstVideoAggregatorPad, prepare_frame_start, void, (void* pad, void* vagg, void* buffer, void* prepared_frame), "pppp", pad, vagg, buffer, prepared_frame);
WRAPPER(GstVideoAggregatorPad, prepare_frame_finish, void, (void* pad, void* vagg, void* prepared_frame), "ppp", pad, vagg, prepared_frame);

#define SUPERGO()                       \
    GO(update_conversion_info, vFp);    \
    GO(prepare_frame, iFpppp);          \
    GO(clean_frame, vFppp);             \
    GO(prepare_frame_start, vFpppp);    \
    GO(prepare_frame_finish, vFppp);    \

// wrap (so bridge all calls, just in case)
void wrapGstVideoAggregatorPadClass(my_GstVideoAggregatorPadClass_t* class)
{
    wrapGstAggregatorPadClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoAggregatorPad (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoAggregatorPadClass(my_GstVideoAggregatorPadClass_t* class)
{
    unwrapGstAggregatorPadClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoAggregatorPad (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoAggregatorPadClass(my_GstVideoAggregatorPadClass_t* class)
{
    bridgeGstAggregatorPadClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoAggregatorPad (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstVideoAggregatorPadInstance(my_GstVideoAggregatorPad_t* class)
{
    unwrapGstAggregatorPadInstance(&class->parent);
}
// autobridge
void bridgeGstVideoAggregatorPadInstance(my_GstVideoAggregatorPad_t* class)
{
    bridgeGstAggregatorPadInstance(&class->parent);
}
#undef SUPERGO
// ----- GstGLBaseSrcClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstGLBaseSrc, gl_start, int, (void* src), "p", src);
WRAPPER(GstGLBaseSrc, gl_stop, void, (void* src), "p", src);
WRAPPER(GstGLBaseSrc, fill_gl_memory, int, (void* src, void* mem), "pp", src, mem);

#define SUPERGO()               \
    GO(gl_start, iFp);          \
    GO(gl_stop, vFp);           \
    GO(fill_gl_memory, iFpp);   \

// wrap (so bridge all calls, just in case)
void wrapGstGLBaseSrcClass(my_GstGLBaseSrcClass_t* class)
{
    wrapGstPushSrcClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstGLBaseSrc (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstGLBaseSrcClass(my_GstGLBaseSrcClass_t* class)
{
    unwrapGstPushSrcClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstGLBaseSrc (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstGLBaseSrcClass(my_GstGLBaseSrcClass_t* class)
{
    bridgeGstPushSrcClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstGLBaseSrc (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstGLBaseSrcInstance(my_GstGLBaseSrc_t* class)
{
    unwrapGstPushSrcInstance(&class->parent);
}
// autobridge
void bridgeGstGLBaseSrcInstance(my_GstGLBaseSrc_t* class)
{
    bridgeGstPushSrcInstance(&class->parent);
}
// ----- GstAudioDecoderClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstAudioDecoder, start, int,(void* dec), "p", dec);
WRAPPER(GstAudioDecoder, stop, int,(void* dec), "p", dec);
WRAPPER(GstAudioDecoder, set_format, int,(void* dec, void* caps), "pp", dec, caps);
WRAPPER(GstAudioDecoder, parse, int,(void* dec, void* adapter, void* offset, void* length), "pppp", dec, adapter, offset, length);
WRAPPER(GstAudioDecoder, handle_frame, int,(void* dec, void* buffer), "pp", dec, buffer);
WRAPPER(GstAudioDecoder, flush, void ,(void* dec, int hard), "pi", dec, hard);
WRAPPER(GstAudioDecoder, pre_push, int,(void* dec, void* buffer), "pp", dec, buffer);
WRAPPER(GstAudioDecoder, sink_event, int,(void* dec, void* event), "pp", dec, event);
WRAPPER(GstAudioDecoder, src_event, int,(void* dec, void* event), "pp", dec, event);
WRAPPER(GstAudioDecoder, open, int,(void* dec), "p", dec);
WRAPPER(GstAudioDecoder, close, int,(void* dec), "p", dec);
WRAPPER(GstAudioDecoder, negotiate, int,(void* dec), "p", dec);
WRAPPER(GstAudioDecoder, decide_allocation, int,(void* dec, void* query), "pp", dec, query);
WRAPPER(GstAudioDecoder, propose_allocation, int,(void* dec, void* query), "pp", dec, query);
WRAPPER(GstAudioDecoder, sink_query, int,(void* dec, void* query), "pp", dec, query);
WRAPPER(GstAudioDecoder, src_query, int,(void* dec, void* query), "pp", dec, query);
WRAPPER(GstAudioDecoder, getcaps, void*,(void* dec, void*  filter), "pp", dec, filter);
WRAPPER(GstAudioDecoder, transform_meta, int,(void* enc, void* outbuf, void* meta, void* inbuf), "pppp", enc, outbuf, meta, inbuf);

#define SUPERGO()                       \
    GO(start, iFp);                     \
    GO(stop, iFp);                      \
    GO(set_format, iFpp);               \
    GO(parse, iFpppp);                  \
    GO(handle_frame, iFpp);             \
    GO(flush, vFpi);                    \
    GO(pre_push, iFpp);                 \
    GO(sink_event, iFpp);               \
    GO(src_event, iFpp);                \
    GO(open, iFp);                      \
    GO(close, iFp);                     \
    GO(negotiate, iFp);                 \
    GO(decide_allocation, iFpp);        \
    GO(propose_allocation, iFpp);       \
    GO(sink_query, iFpp);               \
    GO(src_query, iFpp);                \
    GO(getcaps, pFpp);                  \
    GO(transform_meta, iFpppp);         \

// wrap (so bridge all calls, just in case)
void wrapGstAudioDecoderClass(my_GstAudioDecoderClass_t* class)
{
    wrapGstElementClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstAudioDecoder (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstAudioDecoderClass(my_GstAudioDecoderClass_t* class)
{
    unwrapGstElementClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstAudioDecoder (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstAudioDecoderClass(my_GstAudioDecoderClass_t* class)
{
    bridgeGstElementClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstAudioDecoder (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstAudioDecoderInstance(my_GstAudioDecoder_t* class)
{
    unwrapGstElementInstance(&class->parent);
}
// autobridge
void bridgeGstAudioDecoderInstance(my_GstAudioDecoder_t* class)
{
    bridgeGstElementInstance(&class->parent);
}
// ----- GstAudioEncoderClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstAudioEncoder, start, int, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, stop, int, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, set_format, int, (void* enc, void* info), "pp", enc, info);
WRAPPER(GstAudioEncoder, handle_frame, int, (void* enc, void* buffer), "pp", enc, buffer);
WRAPPER(GstAudioEncoder, flush, void, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, pre_push, int, (void* enc, void* *buffer), "pp", enc, buffer);
WRAPPER(GstAudioEncoder, sink_event, int, (void* enc, void* event), "pp", enc, event);
WRAPPER(GstAudioEncoder, src_event, int, (void* enc, void* event), "pp", enc, event);
WRAPPER(GstAudioEncoder, getcaps, void*, (void* enc, void* filter), "pp", enc, filter);
WRAPPER(GstAudioEncoder, open, int, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, close, int, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, negotiate, int, (void* enc), "p", enc);
WRAPPER(GstAudioEncoder, decide_allocation, int, (void* enc, void* query), "pp", enc, query);
WRAPPER(GstAudioEncoder, propose_allocation, int, (void* enc, void*  query), "pp", enc, query);
WRAPPER(GstAudioEncoder, transform_meta, int, (void* enc, void* outbuf, void* meta, void* inbuf), "pppp", enc, outbuf, meta, inbuf);
WRAPPER(GstAudioEncoder, sink_query, int, (void* enc, void* query), "pp", enc, query);
WRAPPER(GstAudioEncoder, src_query, int, (void* enc, void* query), "pp", enc, query);

#define SUPERGO()                       \
    GO(start, iFp);                     \
    GO(stop, iFp);                      \
    GO(set_format, iFpp);               \
    GO(handle_frame, iFpp);             \
    GO(flush, vFp);                     \
    GO(pre_push, iFpp);                 \
    GO(sink_event, iFpp);               \
    GO(src_event, iFpp);                \
    GO(getcaps, pFpp);                  \
    GO(open, iFp);                      \
    GO(close, iFp);                     \
    GO(negotiate, iFp);                 \
    GO(decide_allocation, iFpp);        \
    GO(propose_allocation, iFpp);       \
    GO(transform_meta, iFpppp);         \
    GO(sink_query, iFpp);               \
    GO(src_query, iFpp);                \

// wrap (so bridge all calls, just in case)
void wrapGstAudioEncoderClass(my_GstAudioEncoderClass_t* class)
{
    wrapGstElementClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstAudioEncoder (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstAudioEncoderClass(my_GstAudioEncoderClass_t* class)
{
    unwrapGstElementClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstAudioEncoder (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstAudioEncoderClass(my_GstAudioEncoderClass_t* class)
{
    bridgeGstElementClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstAudioEncoder (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstAudioEncoderInstance(my_GstAudioEncoder_t* class)
{
    unwrapGstElementInstance(&class->parent);
}
// autobridge
void bridgeGstAudioEncoderInstance(my_GstAudioEncoder_t* class)
{
    bridgeGstElementInstance(&class->parent);
}
// ----- GstVideoFilterClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstVideoFilter, set_info, int, (void* filter, void* incaps, void* in_info, void* outcaps, void* out_info), "ppppp", filter, incaps, in_info, outcaps, out_info);
WRAPPER(GstVideoFilter, transform_frame, int, (void* filter, void* inframe, void* outframe), "ppp", filter, inframe, outframe);
WRAPPER(GstVideoFilter, transform_frame_ip, int, (void* filter, void* frame), "pp", filter, frame);

#define SUPERGO()                       \
    GO(set_info, iFppppp);              \
    GO(transform_frame, iFppp);         \
    GO(transform_frame_ip, iFpp);       \

// wrap (so bridge all calls, just in case)
void wrapGstVideoFilterClass(my_GstVideoFilterClass_t* class)
{
    wrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstVideoFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstVideoFilterClass(my_GstVideoFilterClass_t* class)
{
    unwrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstVideoFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstVideoFilterClass(my_GstVideoFilterClass_t* class)
{
    bridgeGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstVideoFilter (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstVideoFilterInstance(my_GstVideoFilter_t* class)
{
    unwrapGstBaseTransformInstance(&class->parent);
}
// autobridge
void bridgeGstVideoFilterInstance(my_GstVideoFilter_t* class)
{
    bridgeGstBaseTransformInstance(&class->parent);
}
// ----- GstAudioFilterClass ------
// wrapper x86 -> natives of callbacks
WRAPPER(GstAudioFilter, setup, int, (void* filter, void* info), "pp", filter, info);

#define SUPERGO()       \
    GO(setup, iFpp);    \

// wrap (so bridge all calls, just in case)
void wrapGstAudioFilterClass(my_GstAudioFilterClass_t* class)
{
    wrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) class->A = reverse_##A##_GstAudioFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// unwrap (and use callback if not a native call anymore)
void unwrapGstAudioFilterClass(my_GstAudioFilterClass_t* class)
{
    unwrapGstBaseTransformClass(&class->parent_class);
    #define GO(A, W)   class->A = find_##A##_GstAudioFilter (W, class->A)
    SUPERGO()
    #undef GO
}
// autobridge
void bridgeGstAudioFilterClass(my_GstAudioFilterClass_t* class)
{
    bridgeGstBaseTransformClass(&class->parent_class);
    #define GO(A, W) autobridge_##A##_GstAudioFilter (W, class->A)
    SUPERGO()
    #undef GO
}
#undef SUPERGO

void unwrapGstAudioFilterInstance(my_GstAudioFilter_t* class)
{
    unwrapGstBaseTransformInstance(&class->parent);
}
// autobridge
void bridgeGstAudioFilterInstance(my_GstAudioFilter_t* class)
{
    bridgeGstBaseTransformInstance(&class->parent);
}
