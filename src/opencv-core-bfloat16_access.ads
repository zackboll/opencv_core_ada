with OpenCV.Core.Channel_Access;

--  Exact CV_16BF words, including signed zeros and NaN payloads.

package OpenCV.Core.BFloat16_Access is new
  OpenCV.Core.Channel_Access (BFloat16_Value, BFloat16);
