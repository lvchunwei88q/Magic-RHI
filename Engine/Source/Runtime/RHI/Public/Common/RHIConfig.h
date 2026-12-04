#pragma once

/*
* This is the base RHI configuration.
*/

// Swap chain close full screen
// -------------------------------------- Can be configured dynamically ---------------------------------------------
#ifndef RHI_SWAP_CHAIN_CLOSE_FULL_SCREEN
#define RHI_SWAP_CHAIN_CLOSE_FULL_SCREEN true
#endif

// Descriptor heap size
// -------------------------------------- Can be configured dynamically ---------------------------------------------
#ifndef RHI_DESCRIPTOR_HEAP_SIZE_STANDARD
#define RHI_DESCRIPTOR_HEAP_SIZE_STANDARD 1024
#endif

// Sampler heap size
// -------------------------------------- Can be configured dynamically ---------------------------------------------
#ifndef RHI_DESCRIPTOR_HEAP_SIZE_SAMPLER
#define RHI_DESCRIPTOR_HEAP_SIZE_SAMPLER 256
#endif

// Render target heap size
// -------------------------------------- Can be configured dynamically ---------------------------------------------
#ifndef RHI_DESCRIPTOR_HEAP_SIZE_RENDER_TARGET
#define RHI_DESCRIPTOR_HEAP_SIZE_RENDER_TARGET 32
#endif

// Depth stencil heap size
// -------------------------------------- Can be configured dynamically ---------------------------------------------
#ifndef RHI_DESCRIPTOR_HEAP_SIZE_DEPTH_STENCIL
#define RHI_DESCRIPTOR_HEAP_SIZE_DEPTH_STENCIL 32
#endif

/*
* For modern APIs, we need to manually configure multiple buffers, so you can change the value here as needed.
* Be aware that this will also create the corresponding amount of necessary resources, so bigger isn't always better.
* -------------------------------------- Can be configured dynamically ---------------------------------------------
*/
#ifndef RHI_MULTI_BUFFERING
#define RHI_MULTI_BUFFERING 3
#endif

#ifndef MAX_RENDER_TARGETS
#define MAX_RENDER_TARGETS 8 // Maximum number of render targets
#endif

#ifndef MAX_VERTEX_BUFFER_SLOTS
#define MAX_VERTEX_BUFFER_SLOTS 16 // Maximum number of vertex buffer slots
#endif

// Enable resource debug info
#ifndef RHI_ENABLE_DEBUG_INFO
    #if defined(_DEBUG) || !defined(NDEBUG)
        #define RHI_ENABLE_DEBUG_INFO 1
    #else
        #define RHI_ENABLE_DEBUG_INFO 0
    #endif
#endif