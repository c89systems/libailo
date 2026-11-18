local ailo=require('ailo')
local root=assert(arg[1])
local function ok(v,e)assert(v,e and (e.code..': '..e.message));return v end
local function busy(fn)local v,e=fn();assert(not v and e.code=='busy')end
for _,name in ipairs{'nano','seg-nano'}do
  local c,h,emitter
  local f=assert(io.open(root..'/'..name..'-reference/source.png','rb'))
  local bytes=assert(f:read('a'));assert(f:close())
  local marker={message='resolver callback cause'}
  local fail=false
  c=ok(ailo.new_vision_rfdetr{source={local_path=root..'/'..name..'-f16.gguf',progress=function()
    busy(function()return c:close()end);busy(function()return h:close()end)
    collectgarbage('collect');return true
  end},lazy=true,backend='cpu',threads=2})
  h=ok(ailo.new_roboflow_handler{models={{model_id='fixture/1',context=c}},resolver=function(reference,emit)
    assert(reference.kind=='url' and reference.value=='https://fixture.invalid/image.png')
    assert(reference.max_bytes>=#bytes and reference.timeout_ms>0)
    busy(function()return c:close()end);busy(function()return h:close()end)
    emitter=emit
    if fail then error(marker)end
    for at=1,#bytes,4093 do assert(emit(bytes:sub(at,at+4092)))end
    return true
  end})
  local function transport()
    local t={chunks={},aborts=0,finishes=0,maximum=0}
    function t:begin(headers)self.headers=headers end
    function t:write(s)self.maximum=math.max(self.maximum,#s);self.chunks[#self.chunks+1]=s;collectgarbage('collect')end
    function t:finish()self.finishes=self.finishes+1 end
    function t:abort()self.aborts=self.aborts+1 end
    return t
  end
  local request={method='POST',target=name=='nano' and '/infer/object_detection' or '/infer/instance_segmentation',
    content_type='application/json',body='{"model_id":"fixture/1","image":{"type":"url","value":"https://fixture.invalid/image.png"},"confidence":0.5,"max_detections":10,"response_mask_format":"rle"}'}
  local t=transport()
  local info=ok(h:handle(request,t))
  assert(info.completed and not info.aborted and t.headers.status==200 and t.maximum<=4096)
  local body=table.concat(t.chunks)
  assert(body:find('"class":"dog"',1,true) and body:find('"image":{"width":720,"height":1280}',1,true))
  if name=='seg-nano'then assert(body:find('"mask_format":"rle"',1,true))end
  assert(not pcall(emitter,'late bytes'))
  fail=true;t=transport()
  local result,e=h:handle(request,t)
  assert(not result and e.code=='sink_failed' and e.cause==marker and e.info.completed and t.headers.status==400)
  assert(not table.concat(t.chunks):find(marker.message,1,true))
  assert(not pcall(emitter,'late bytes'));emitter=nil
  ok(h:close());ok(c:close());collectgarbage('collect')
end
print('Roboflow Lua Nano/Seg-Nano inference, chunked resolver, callback causes and inactive emitters passed')
