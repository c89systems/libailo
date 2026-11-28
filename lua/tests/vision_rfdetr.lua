local ailo=require('ailo')
local path=assert(arg[1])
local function ok(v,e) assert(v,e and (e.code..': '..e.message)); return v end
local function fails(code,fn)
  local v,e=fn(); assert(v==nil and e and e.code==code,tostring(e and e.code));return e
end
local f=assert(io.open(path,'wb'));assert(f:write('GGUF'..string.char(3)..string.rep('\0',19)));assert(f:close())
local function config(progress)
  return {source={local_path=path,progress=progress},backend='cpu',lazy=true,threads=1}
end
do
  local source={offline=true,cache_root=path..'.empty-cache'}
  local c=ok(ailo.new_vision_rfdetr{lazy=true,source=source})
  ok(c:close())
  fails('download_failed',function()return ailo.new_vision_rfdetr{source=source}end)
end
fails('invalid_argument',function()return ailo.new_vision_rfdetr{source={repo='fixture/incomplete'}}end)
do
  local c=ok(ailo.new_vision_rfdetr(config()))
  ok(c:unload());ok(c:unload())
  assert(ok(c:capabilities()):find('"loaded":false',1,true))
  assert(ok(c:devices()):find('CPU',1,true))
  fails('invalid_argument',function()return c:detect({data='xx',format='rgb8',width=1,height=1})end)
  fails('unsupported',function()return c:detect('GIF89a')end)
  fails('invalid_argument',function()return c:detect('x',{score_threshold=-1})end)
  fails('invalid_argument',function()return c:detect('x',{class_ids={-1}})end)
  fails('invalid_argument',function()return c:detect('x',{unknown=true})end)
  fails('model_failed',function()return c:load()end)
  ok(c:cancel());ok(c:close());ok(c:close())
  fails('invalid_argument',function()return c:load()end)
  fails('invalid_argument',function()return c:unload()end)
end
do
  local c,calls
  calls=0
  c=ok(ailo.new_vision_rfdetr(config(function()
    calls=calls+1
    fails('busy',function()return c:load()end)
    fails('busy',function()return c:unload()end)
    fails('busy',function()return c:capabilities()end)
    fails('busy',function()return c:close()end)
    ok(c:cancel());collectgarbage('collect');return true
  end)))
  fails('cancelled',function()return c:load()end)
  assert(calls>0 and ok(c:capabilities()):find('"loaded":false',1,true))
  ok(c:close())
end
do
  local marker={message='vision callback marker'}
  local c=ok(ailo.new_vision_rfdetr(config(function()error(marker)end)))
  local e=fails('sink_failed',function()return c:load()end)
  assert(e.cause==marker);ok(c:close())
end
for _=1,20 do
  local c <close> =ok(ailo.new_vision_rfdetr(config()))
  assert(ok(c:capabilities()):find('"variant":null',1,true))
end
assert(os.remove(path));collectgarbage('collect')
