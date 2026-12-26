with OpenCV.Core.Channel_Access;

--  Exact CV_64U channels with no floating-point intermediate.

package OpenCV.Core.UInt64_Access is new
  OpenCV.Core.Channel_Access (UInt64_Value, UInt64);
