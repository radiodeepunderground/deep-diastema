# RDU · Gains réservés aux encodeurs MP3 partagés de la station
def rdu_mp3_gain(fmt) =
  desc = string(fmt)
  if string.contains(substring='codec="libmp3lame"', desc) then
    if string.contains(substring='b="256k"', desc) then 0.944060876286
    elsif string.contains(substring='b="128k"', desc) then 0.831763771103
    else 1.0 end
  else 1.0 end
end

def replaces ffmpeg.encode.audio(~id=null, fmt, src) =
  gain = rdu_mp3_gain(fmt)
  adjusted = if gain == 1.0 then src else amplify(override=null, gain, src) end
  ffmpeg.encode.audio(id=id, fmt, adjusted)
end
