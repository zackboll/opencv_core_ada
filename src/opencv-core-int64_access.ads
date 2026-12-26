with OpenCV.Core.Channel_Access;

--  Exact CV_64S channels with no floating-point intermediate.

package OpenCV.Core.Int64_Access is new
  OpenCV.Core.Channel_Access (Int64_Value, Int64);
