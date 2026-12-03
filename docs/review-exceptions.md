# Review exceptions

## Conversation repository member order

The public `ailo_conversation_query` callback contract in `include/ailo/openai.h`
requires providers to preserve stored field order, with `type` preceding
`encrypted_content`. The HTTP item projection streams each row and uses its type
to decide whether encrypted content can be emitted. Providers that reorder those
members fall outside this contract. Revisit this if the repository API gains a
separate way for a streaming reader to obtain the item type before the payload.
