# Sampling

## Introduction
[Sampling parameters](https://docs.blender.org/manual/en/latest/render/cycles/render_settings/sampling.html) are the first thing that I setup after selecting my resolution in cycles. And the confusion that I have always had is that should I always go for the largest possible number that my computer can handle (which I used to do for the most part) or the lowest possible number that delivers reasonable image quality.  
For most of my projects, I ended up using the default 4096 max samples for still images and reducing to 512 to 1024 for animations to save some render time; always leaving min samples to default 0.
Everytime I read about render-time optimization, all the tutorials asked me to reduce the samples when needed and I (like most of the artists would naturally do) thought that if the default is 4096 and my computer is able to handle it, then why lower it unless absolutely necessary. So lets understand samples.

The world has effectively infinite resolution. But due to computation limits and display tech for which we aim to deliver our renders, we need to limit our resolution to a resonable size. Now take a look at this setup.  
We have a quad with an 8x8 checkerboard patter and basic ray quad intersection setup. And I have set it up such that we are casting one ray per pixel.  
![near checkerboard quad](./0.png)

When casing only a single ray per pixel, if we move the quad further back only a few rays hit it, then all rays might intersect only white tiles, or only black, then in scenario like these we are loosing information and we only see a 2x2 quad.  
![far checkerboard quad](./1.png)

In the real world, we do not loose the number of quads when seeing from distance, instead things grey out. To understand how we can achieve that in our simulation, we first need to understand what are digital images and pixels.

## Digital Images and Pixels

> A [digital image](https://www.esa.int/Education/8._Digital_image_processing) is a chorological matrix of pixel values. The size of the squares in the grid, the pixel, is equal to the spatial resolution of the image and depend upon the instrument providing the data. Similarly the numbers in the grid are determined by the ability of the equipment to distinguish variations. Digital images often contain values between 0 and 255, which are matched exactly by the capacity of 1 byte in the computer.

To put is simply, it is a digital capture of light (in our case, a simulation of light). And you can think of light as a [continuous math function](https://en.wikipedia.org/wiki/Continuous_function). A function is said to be continuous when a slight change in its argument induces atleast a slight change in its resulting value. For example, sin(x) is a continuous function. Where a slight change in its argument `x` results in a change in its value.
![sine wave](./2.png)

In other words, if I ask you *what is the value of this function?*, instead of replying me with a definite answer, you will ask me ***for what x*** am I asking the value. And for infinite values of `x` (1, 1.1, 1.01, 1.001, 1.0001 and so on) there will be a different value for `y`.

Similarly, the light rays are also continuous in nature. With each color of the [visible spectrum](https://en.wikipedia.org/wiki/Visible_spectrum) having a different frequency and wavelength. When capturing such signal (such as taking a photograph), the system doesn't record continuous waves; it captures values at fixed intervals. So instead of capturing the value of `y` for all the infinite gaps 1.1, 1.01, 1.001, 1.0001..., we only capture the values for 1.1, 1.2, 1.3, etc. And as a result we get a digital image that is a rectilinear array of pixels.
![samples of the sine wave](./3.png)
We take a detailed look at this mathematical process of sampling and quantization later in the [camera chapter](#TODO).

> [A pixel is a point sample](https://www.researchgate.net/publication/244986797_A_Pixel_Is_Not_A_Little_Square_A_Pixel_Is_Not_A_Little_Square_A_Pixel_Is_Not_A_Little_Square). It exists only at a point. For a color picture, a pixel might actually contain three samples, one for each primary color contributing to the picture at the sampling point. We can still think of this as a point sample of a color.

When capturing a digital image (and audio as well), since we take individual snapshot measurements at fixed intervals, we would need some way to reconstruct that captured image into a signal such that those infinite gaps are filled and are not noticeable to the human eye. We need a way to convert it back into an analog signal and show it via some display technology.  
A [reconstruction filter](https://en.wikipedia.org/wiki/Reconstruction_filter) is the formula or a *low-pass filter* that constructs a smooth analog signal from a digital input. In other words, instead of relying the individual snapshot, we refer to the neighbouring samples as well and reconstruct the signal by taking some (weighted) average of the neighbouring samples.

In context of images you can think of a filter as a [convolution operation](https://developer.nvidia.com/discover/convolution) over each of the pixel of our image. The idea is that while reconstructing the image back, instead of directly reading the pixel values, we take some weight of the neighbouring pixel values (both horizontal and vertical) as well and then calculate the final color to be displayed. 

[![convolution](https://d29g4g2dyqv443.cloudfront.net/sites/default/files/pictures/2018/convolution-2.gif)](https://developer.nvidia.com/discover/convolution)

## What are samples?
The reason why we went through all these seemingly unrelated theory, is because this relates directly to where we shoot the camera rays and how we combine their radiance values into a final image. Because the values that the rays are going to give us are essentially the pixel values and instead of using just one value to reconstruct our image, we need multiple surrounding its neighbours.

> [Sampling](https://docs.blender.org/manual/en/latest/render/cycles/render_settings/sampling.html) is the process of tracing rays from the camera into the scene and bouncing them around until they reach a light source such as a Light object, an emissive mesh, or the world background. The algorithm for this is known as the integrator.
> - Viewport (Max) Samples
>   - **The number of paths to trace per pixel** in the 3D Viewport (when using the Rendered shading mode). Setting this value to zero enables indefinite sampling.
> - Render (Max) Samples
>   - **The number of paths to trace per pixel** in the final render. A higher number results in a cleaner image at the cost of a longer render time.
> - Time Limit
>   - Stops rendering if the time exceeds the limit, even if the desired sample count hasn’t been reached yet. Setting this value to zero disables the limit.

*The number of paths to trace per pixel* is now much more clear. The higher the number, the more rays will be casted and will be used to reconstruct our image. And if we increase the numeber of samples in our checkerboard experiment, we do indeed see a grey square instead of a 2x2 grid.

![far checkerboard quad with more samples](./4.png)

## How does it work in practice?

In path tracing, converge means a pixel's running average color has stopped changing noticeably as you add more samples. It has settled close to its true, noise-free lighting value. In any path tracer, every sample shoots a random ray path and updates that pixel's average. When the average of all the samples stabilizes *enough* that shooting more rays there is no longer visually worth the compute time.

![example samples implementation](./5.excalidraw.png)

To understand this deeper at how cycles implements samples in code, we first need to understand the basic flow and what is the core behind this number. In the checkerboard demo, the image shows how the compute shader is implemented. The compute shader runs for each pixel of the image and the `ray_color` is called for each ***sample***. The `ray_color` casts a ray and does a collision check on the quad. If the ray hits the quad, we sample the 8x8 checkerboard else we draw the sky color. At its core, it is the number of times path tracing will happen per pixel. Artists can glance over this section.

![cycles samples implementation](./6.excalidraw.png)

The `samples` specified in blender's UI is provided via the host application in `SessionParams` to Cycles. When the `Session::thread_run()` function executes, it calls the `Session::run_main_render_loop()` via `Session::thread_render()` function. The render loop is the core of the renderer, which runs in a loop until the render is finished or canceled. When the `Session` object is created, it internally creates a `PathTrace` object. The render loop requests a `RenderWork` from the `RenderScheduler` in `Session::run_update_for_next_iteration()` and provides the work to the `PathTrace::render()` for the path tracing. The RenderWork is a slice of the render along the samples axis and contains our number of samples. What I mean by that is that out of 4096 samples, each render work will be responsible for a certain section of those 4096 samples. So it might be broken into sequential RenderWork packets covering samples [0], [1..2], [3..6], [7..14], [15..30], and so on. The reason why this is needed is because if you hardcode samplesPerPixel = 4096 into a single GPU dispatch on a complex scene, your OS display driver may time out, the UI locks up, and you cannot inspect progress or cancel early. This also helps in providing progressive visual feedback, non-blocking cancellations, viewport interactions, multi device load balancing.
Before requesting a render work, the session sets the parameter info to the render scheduler via the `RenderScheduler::set_sample_params()`. Along with the number of samples, the session also passes the sample subset info (the settings that you find in the Properties >> Render >> Sampling >> Advanced >> Sample Subset). 
The `RenderScheduler::set_sample_params()` function ensures that the number of samples that the renderer uses is less than the `Integrator::MAX_SAMPLES` and is within the subset (if the subset feature is used) and it stores the sample count in `num_samples_`. The MAX_SAMPLES value is $2^{24} = 16777216$ beyond which precision issues might happen for sampling patterns.

![cycles samples rules](./7.excalidraw.png)

The render scheduler maintains an internal state of the number of samples for which the rendering is finished in a variable `state_.num_rendered_samples`. To request a render work, session calls `RenderScheduler::get_render_work()`. The render schedueler sets the `start_sample`, `num_samples` and `sample_offset` for the render work that is provided for path tracing.
The `start_sample` is calculated simply by doing `sample_offset_ + state_.num_rendered_samples` and the `sample_offset_` is the same session parameter value set via the `set_sample_params()`.
For the `num_samples` the scheduler takes care of many things. It mainly takes care of how many samples should the device trace right now before stopping to update the screen, check for adaptive sampling, or let the user cancel. It always starts with `num_samples = 1` which gives instant feedback on screen (which is one of the important design choice of cycles). It takes care of performing a low resolution render with controlled samples when the user is navigating the viewport in render view.
Then based on the "previous path tracing average time per sample" and the "display's update interval", the function calculates the number of samples that the renderer can work on per update tick which is rounded to the nearest $2^{n}$ number. This is the maximum number of samples the system can work on every time the render loop calls the path trace function. And the minimum of this $2^{n}$ value and `num_samples_ - state_.num_rendered_samples` is considered for the number of samples to render.

![occupancy corrected samples](./8.excalidraw.png)

When enough statistics is available and doing an offline rendering, cycles prefers to keep the device occupied. The aim is to prevent your GPU from sitting mostly idle during the later stages of a final F12 or command-line render, while ensuring batch sizes never grow so large that Blender stops responding. At sample 0, every pixel in the image needs tracing, so occupancy is 1.0 (100%). Later in the render, occupancy drops sharply. Easy regions (flat walls, sky) hit the noise threshold early and turn off, leaving few noisy pixels (glass, hair, volumes) still active. In complex scenes, most rays terminate in 1–2 bounces while a small handful rays bounce 16+ times inside dense foliage or subsurface scattering. When occupancy drops below 0.5 (50%), dispatching only a few samples per active pixel leaves most GPU cores idle.
The path tracer provides the occupancy statistics for each RenderWork. If the occupancy is reported and the rendering is happening in background (final F12 render or commandline render), the function changes the samples to maximise the hardware occupancy and utilization. If the GPU is less than 50% full (< 0.5f), Cycles compensates by stacking multiple samples per active pixel into the same wavefront dispatch, targeting 70% (0.7f) occupancy.

$$\text{ratio} = \frac{0.7}{\text{occupancy}}, \qquad \text{num\_samples\_to\_occupy} = \text{round}(\text{occupancy\_num\_samples} \times \text{ratio})$$

Scaling sample counts up by 7 or 20 carries a risk: on a heavy scene, a single batch could take minutes to complete, freezing progress updates and ignoring the Esc key. Cycles caps how long a single batch is allowed to run based on how the render was launched. In commandline mode, there is no time limit cap. Nobody is watching a UI or clicking cancel; maximum GPU throughput wins. 
In F12 render, for the first 10 seconds, the path tracing time limit is 2 seconds. This gives rapid early feedback so you can immediately spot a bad camera angle, missing texture, or wrong lighting and hit Esc during those first 10 seconds. Once you've let the render run past 10 seconds, Cycles assumes the setup is good and allows 15-second batches for high GPU occupancy. When the remaining render time becomes less than the the path tracing render time, the remaining render time is considered.

$$\text{predicted\_render\_time} = \frac{\text{num\_samples\_to\_occupy} \times t_{\text{last\_sample}}}{\text{ratio\_to\_increase\_occupancy}}$$

Dividing by ratio_to_increase_occupancy prevents Cycles from overestimating the batch duration. If the predicted time still exceeds path_tracing_time_limit, num_samples_to_occupy is scaled back down proportionally to fit inside the time budget. Finally, Cycles compares the normal display-paced sample count `num_samples_to_render` against the occupancy-boosted count (`num_samples_to_occupy`, clamped to the remaining samples left in the frame `max_num_samples_to_render`) and picks the larger of the two—ensuring the GPU stays fed without overshooting the target sample count.

```
num_samples_to_render = max(num_samples_to_render, min(num_samples_to_occupy, max_num_samples_to_render));
```

When use_volumes is true, the `num_samples_to_render` is capped at the next power of two (1 - 2 - 4 - 8 - 16 - 32 - 64...). Volumes change the cost and predictability of a single sample compared to a surface-only scene. Instead of hitting a triangle and evaluating a shader once, rays passing through a volume have to march through the medium across multiple steps controlled by Step Rate and Max Steps. One ray might exit a thin fog box in a couple of steps while a neighboring ray takes far more work inside dense geometry or smoke. If a scene only has a few volume pixels left active (low occupancy), RenderScheduler's occupancy compensator would normally multiply the batch size way up to fill the GPU. But since rendering even a few pixels of a volume may require a lot of work, forcing a stop at every power-of-two boundary prevents a single RenderWork packet from ballooning into a huge, uninterruptible dispatch. We will explore volume rendering later in detail.
Finally if adaptive sampling is enabled, it aligns the `num_samples_to_render` otherwise returns it as it is.

## What is Adaptive Sampling?

Earlier we determined that when the average of all the samples stabilizes *enough* that shooting more rays there is no longer visually worth the compute time. A converged pixel would mean adding another 32 or 64 samples changes the pixel's color by less than a tiny fraction. To define *enough*; that *tiny fraction* is determined by the `Noise Threshold` setting in **Adaptive Sampling**.

When blender calls the BlenderSync::sync_integrator(), it calls sets the params from the blender UI directly to the integrator. Simillarly, any app using cycles would fill these properties.
```Cpp
Integrator *integrator = scene->integrator;
// ...
integrator->set_use_adaptive_sampling(use_adaptive_sampling);
integrator->set_adaptive_threshold(get_float(cscene, "adaptive_threshold"));
integrator->set_adaptive_min_samples(get_int(cscene, "adaptive_min_samples"));
```
**Min Samples** sets the minimum number of samples every pixel receives before the **Noise Threshold** can turn it off. Unless *Max Samples* or a *Time Limit* stops the render first.
The integrator refers to the samples from the SessionParams ie the number that comes from blender ui, as `aa_samples`. When the `adaptive_threshold` is left `0` by the user, the integrator sets it automatically to `1 / aa_samples`. This isn't necessarily the most optimal value, rather it is just a proportionally tighter noise target. As the number of samples increase, threshold becomes smaller.
The integrator automatically disables the adaptive sampling if the denoiser upscale factor is not 1. In other words, instead of rendering at full resolution and denoising 1:1, if cycles is rendering at a scaled resolution and asking the denoiser to upscale the image to the target output size the adaptive sampling is disabled instead it relies on extra per-pixel render passes to track how many samples each pixel actually received so Cycles can correctly normalize the average color and check convergence. When using a sample subset the threshold is also adjusted by `threshold * sqrt(subset_samples / aa_samples)`.
When the `adaptive_min_samples` is left `0` but user provides a non zero `adaptive_threshold`, this is highly scene dependent, cycles considers `16.0f / pow(adaptive_sampling.threshold, 0.3f)` as the min samples. And finally the min samples are clamped to `4`, in other words min_samples cannot be less than `4`.
After which the threshold is multiplied by an arbitrary factor of `5.0f` that makes the threshold more similar to what is was before.