-- Rows of SurfaceFlinger's frame timeline for trace_processor_shell (-q this file <trace>); benchlib.measure
-- computes the figures from them (frametimeline_metrics). actual_frame_timeline_slice: one row per app frame per
-- layer with what SurfaceFlinger saw (jank_type 'None' when on time; present_type 'On-time Present', 'Late
-- Present', 'Early Present', 'Dropped Frame', 'Unknown Present'). Table and columns as perfetto documents them;
-- not run against a Thor trace by the author.
SELECT ts, dur, layer_name, jank_type, present_type, on_time_finish, gpu_composition
FROM actual_frame_timeline_slice
WHERE layer_name IS NOT NULL
ORDER BY ts;
