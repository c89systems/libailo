#!/usr/bin/env bash
# The ordinary transport fixture, using the production encrypted repository.
set -euo pipefail
[[ $# -eq 3 ]] || exit 2
source "$(dirname -- "${BASH_SOURCE[0]}")/../scripts/serving_test_lib.sh"
serving_start "$1" "$2" "$3"
control '{"pouch":true}'
http 200 POST /responses '{"input":"AILO_REMEMBER:violet","stream":true}'
terminal
parent=$(jq -r .id "$work/terminal.json")
http 200 GET "/responses/$parent"
check '.status=="completed"'
http 200 POST /responses "$(jq -nc --arg id "$parent" '{previous_response_id:$id,input:"AILO_EXPECT:violet",stream:true}')"
terminal
jq -e '.output[0].content[0].text=="AILO_RECALLED:violet"' "$work/terminal.json" >/dev/null
http 200 GET "/responses/$parent/input_items?limit=1&order=asc"
check '.data[0].role=="user"'
http 200 POST /responses '{"input":[{"role":"user","status":"incomplete","content":"Unfinished"},{"role":"assistant","content":"Recorded"}],"store":true}'
status_response=$(jq -r .id "$body_file")
http 200 GET "/responses/$status_response/input_items?order=asc"
check '(.data|map(.status))==["incomplete","completed"] and .data[0].content[0].text=="Unfinished"'
http 200 POST /chat/completions '{"model":"ailo-fixture","messages":[{"role":"user","content":"hello"}],"store":true,"metadata":{"owner":"initial"}}'
chat=$(jq -r .id "$body_file")
http 200 GET "/chat/completions/$chat"
check '.object=="chat.completion"'
http 200 POST "/chat/completions/$chat" '{"metadata":{"owner":"updated"}}'
check '.metadata.owner=="updated"'
http 200 GET '/chat/completions?metadata[owner]=updated'
check '.data|length==1'
http 200 GET "/chat/completions/$chat/messages?limit=1"
check '.data|length==1'
http 200 DELETE "/chat/completions/$chat"
http 404 GET "/chat/completions/$chat"
http 200 POST /chat/completions '{"model":"ailo-fixture","store":true,"messages":[{"role":"user","content":"Check both."},{"role":"assistant","content":"Checking.","tool_calls":[{"id":"call_a","type":"function","function":{"name":"lookup","arguments":"{}"}},{"id":"call_b","type":"function","function":{"name":"lookup","arguments":"{}"}}]},{"role":"tool","tool_call_id":"call_a","content":"First"},{"role":"tool","tool_call_id":"call_b","content":"Second"},{"role":"user","content":"Continue"}]}'
grouped_chat=$(jq -r .id "$body_file")
http 200 GET "/chat/completions/$grouped_chat/messages?limit=1&order=asc"
first_chat_message=$(jq -r '.data[0].id' "$body_file")
http 200 GET "/chat/completions/$grouped_chat/messages?limit=1&order=asc&after=$first_chat_message"
check '.has_more and (.data|length)==1 and .data[0].role=="assistant" and .data[0].content=="Checking." and (.data[0].tool_calls|map(.id))==["call_a","call_b"]'
grouped_message=$(jq -r '.data[0].id' "$body_file")
http 200 GET "/chat/completions/$grouped_chat/messages?limit=1&order=asc&after=$grouped_message"
check '.data[0].role=="tool" and .data[0].tool_call_id=="call_a"'
http 200 POST /conversations '{}'
conversation=$(jq -r .id "$body_file")
http 200 POST /responses "$(jq -nc --arg id "$conversation" '{conversation:$id,input:"AILO_REMEMBER:amber",stream:true}')"
terminal
response=$(jq -r .id "$work/terminal.json")
http 200 GET "/responses/$response"
check '.status=="completed"'
http 200 POST /responses "$(jq -nc --arg id "$conversation" '{conversation:$id,input:"AILO_EXPECT:amber",store:false,stream:true}')"
terminal
jq -e '.output[0].content[0].text=="AILO_RECALLED:amber"' "$work/terminal.json" >/dev/null
http 200 GET "/conversations/$conversation/items?limit=1&order=asc"
check '.data|length==1'
item=$(jq -r '.data[0].id' "$body_file")
http 200 GET "/conversations/$conversation/items/$item"
check '.id=="'"$item"'"'
http 200 DELETE "/conversations/$conversation"
http 200 GET "/conversations/$conversation/items?limit=1"
check '.data|length==1'
http 200 DELETE "/responses/$parent"
http 404 GET "/responses/$parent"
http 200 POST /conversations '{}'
compacted=$(jq -r .id "$body_file")
history=$(jq -nc '[{role:"system",content:"Protected policy"},{role:"user",content:("AILO_REMEMBER:maple "+("x"*12000))},{role:"assistant",content:"Earlier answer"}]')
http 200 POST /responses "$(jq -nc --arg id "$compacted" --argjson history "$history" '{conversation:$id,input:($history+[{role:"user",content:"AILO_EXPECT:maple"}]),context_management:[{type:"compaction",compact_threshold:10000}],store:false}')"
check 'any(.output[];.type=="compaction")'
http 200 POST "/conversations/$compacted/items" '{"items":[]}'
check '.data==[]'
http 200 POST /responses "$(jq -nc --arg id "$compacted" '{conversation:$id,input:"After empty append",store:false}')"
generation=$(jq -r .generations "$work/latest.json")
jq -e '.effective|contains("Historical conversation summary") and (contains("Earlier answer")|not)' "$work/generation-$generation.json" >/dev/null
http 200 POST "/conversations/$compacted/items" '{"items":[{"role":"user","content":"New archived note"}]}'
check '.data|length==1'
http 200 POST /responses "$(jq -nc --arg id "$compacted" '{conversation:$id,input:"After real append",store:false}')"
generation=$(jq -r .generations "$work/latest.json")
jq -e '.effective|contains("Historical conversation summary") and contains("New archived note") and (contains("Earlier answer")|not)' "$work/generation-$generation.json" >/dev/null

http 200 POST /conversations '{}'
pages=$(jq -r .id "$body_file")
http 400 POST "/conversations/$pages/items" '{"items":[{"id":"cannot\nroute","role":"user","content":"invalid"}]}'
http 200 POST "/conversations/$pages/items" '{"items":[{"id":"page-a","role":"user","status":"incomplete","content":"first"},{"id":"page-b","role":"assistant","content":"second"},{"id":"page-c","role":"user","content":"third"}]}'
check '(.data|map(.status))==["incomplete","completed","completed"]'
http 200 GET "/conversations/$pages/items/page-a"
check '.status=="incomplete" and .content[0].text=="first"'
http 200 GET "/conversations/$pages/items?limit=1&order=asc"
check '.data[0].id=="page-a" and .has_more'
http 200 GET "/conversations/$pages/items?limit=1&order=desc&after=page-c"
check '.data[0].id=="page-b" and .has_more'
http 200 DELETE "/conversations/$pages/items/page-b"
http 404 GET "/conversations/$pages/items?limit=1&after=page-b"
http 200 GET "/conversations/$pages/items?limit=1&order=asc&after=page-a"
check '.data[0].id=="page-c" and (.has_more|not)'
http 413 POST /responses "$(jq -nc --arg id "$pages" '{conversation:$id,input:[range(4095)|{role:"user",content:"x"}],store:false}')"
check '.error.message|contains("4096 items")'

# The input and generated answer share the retained part quota.
parts=$(jq -nc '[{role:"user",content:[range(4096)|{type:"input_text",text:"x"}]}]')
http 413 POST /responses "$(jq -c '{input:.,store:true}' <<<"$parts")"
check '.error.message|contains("checkpoint exceeds its 4096 item/part budget")'
http 200 POST /conversations '{}'
oversized=$(jq -r .id "$body_file")
http 413 POST /responses "$(jq -c --arg id "$oversized" '{conversation:$id,input:.,store:false}' <<<"$parts")"
http 200 GET "/conversations/$oversized/items"
check '.data==[]'
http 200 POST /responses "$(jq -c '.[0].content|=.[0:4095] | {input:.,store:true}' <<<"$parts")"
bounded=$(jq -r .id "$body_file")
http 200 POST /responses "$(jq -nc --arg id "$bounded" '{previous_response_id:$id,store:false}')"
check '.status=="completed"'
# Stored canonical messages have more JSON members than their input shorthand.
items=$(jq -nc '[{id:"user",role:"user",content:"hello"}]+[range(4094)|{id:("msg_"+tostring),role:"assistant",content:"x"}]')
http_timeout=45 http 200 POST /responses "$(jq -c '{input:.,store:true}' <<<"$items")"
item_boundary=$(jq -r .id "$body_file")
http 200 POST /responses "$(jq -nc --arg id "$item_boundary" '{previous_response_id:$id,store:false}')"
check '.status=="completed"'
# Imported unfinished calls keep their wire rows and are omitted from replay.
unfinished=$(jq -nc '{type:"function_call",id:"fc_before",status:"incomplete",call_id:"call_before",name:"",arguments:"{"}')
http 200 POST /conversations "$(jq -nc --argjson call "$unfinished" '{items:[{type:"message",id:"msg_before",role:"user",content:"Hello"},$call]}')"
interrupted=$(jq -r .id "$body_file")
http 200 POST "/conversations/$interrupted/items" "$(jq -nc --argjson call "$unfinished" '{items:[$call|.id="fc_after"|.call_id="call_after"]}')"
check '.data[0].status=="incomplete" and .data[0].name=="" and .data[0].arguments=="{"'
http 200 GET "/conversations/$interrupted/items/fc_before"
check '.status=="incomplete" and .arguments=="{"'
http 200 POST /responses "$(jq -nc --arg id "$interrupted" '{conversation:$id,input:"Resume",store:false}')"
check '.status=="completed"'
http 200 DELETE "/conversations/$interrupted/items/msg_before"
http 200 POST /responses "$(jq -nc --arg id "$interrupted" '{conversation:$id,input:"Resume after rebuilding",store:false}')"
check '.status=="completed"'
http 200 POST /responses "$(jq -nc --arg id "$interrupted" --argjson call "$unfinished" '{conversation:$id,store:true,input:[{id:"msg_first",role:"user",content:"First"},($call|.id="fc_submitted"|.call_id="call_submitted"),{id:"msg_last",role:"user",content:"Last"}]}')"
submitted=$(jq -r .id "$body_file")
http 200 GET "/responses/$submitted/input_items?limit=20&order=asc"
check '(.data[-3:]|map(.id))==["msg_first","fc_submitted","msg_last"] and .data[-2].status=="incomplete" and .data[-2].arguments=="{"'
http 200 GET "/conversations/$interrupted/items/fc_submitted"
check '.status=="incomplete" and .arguments=="{"'
http 200 POST /responses "$(jq -nc --arg id "$submitted" '{previous_response_id:$id,input:"Keep going",store:false}')"
check '.status=="completed"'
http 200 POST /responses "$(jq -nc --argjson call "$unfinished" '{input:[$call,{role:"user",content:"Continue"}],store:true}')"
submitted_without_parent=$(jq -r .id "$body_file")
http 200 GET "/responses/$submitted_without_parent/input_items?limit=1&order=asc"
check '.has_more and .data[0].id=="fc_before" and .data[0].status=="incomplete"'
[[ -s "$work/pouch-config/pouch.key" ]]
[[ $(stat -c %a "$work/pouch-config/pouch.key") == 600 ]]
printf 'Production encrypted Pouch HTTP continuation, conversation archive and deletion: passed\n'
