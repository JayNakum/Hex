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

## How does it work in code?
To understand this deeper at how cycles implements samples in code, we first need to understand the basic flow. In the checkerboard demo, this is how the compute shader is implemented. The compute shader runs for each pixel of the image and the `ray_color` is called for each ***sample***. The `ray_color` casts a ray and does a collision check on the quad. If the ray hits the quad, we sample the 8x8 checkerboard else we draw the sky color.

![samples implementation](./5.excalidraw.png)

The `samples` specified in blender's UI is provided via the host application in `SessionParams` to Cycles. When the `Session::thread_run()` function executes, it calls the `Session::run_main_render_loop()` via `Session::thread_render()` function. The render loop is the core of the renderer, which runs in a loop until the render is finished or canceled. When the `Session` object is created, it internally creates a `PathTrace` object. The render loop requests a `RenderWork` from the `RenderScheduler` in `Session::run_update_for_next_iteration()` and provides the work to the `PathTrace::render()` for the path tracing. The RenderWork contains our number of samples. 
Before requesting a render work, the session sets the parameter info to the render scheduler via the `RenderScheduler::set_sample_params()`. Along with the number of samples, the session also passes the sample subset info (the settings that you find in the Properties >> Render >> Sampling >> Advanced >> Sample Subset). 
The `RenderScheduler::set_sample_params()` function ensures that the number of samples that the renderer uses is less than the `Integrator::MAX_SAMPLES` and is within the subset (if the subset feature is used) and it stores the sample count in `num_samples_`. The MAX_SAMPLES value is $2^{24} = 16777216$ beyond which precision issues might happen for sampling patterns. The render scheduler maintains an internal state of the number of samples for which the rendering is finished in a variable called `state_.num_rendered_samples`.

To request a render work, session calls `RenderScheduler::get_render_work()`. The render schedueler sets the `start_sample`, `num_samples` and `sample_offset` for the render work that is provided for path tracing.
The `start_sample` is calculated simply by doing `sample_offset_ + state_.num_rendered_samples` and the `sample_offset_` is the same session parameter value.
For the `num_samples` the scheduler takes care of many things. It always starts with `num_samples = 1` which gives instant feedback on screen. Then 