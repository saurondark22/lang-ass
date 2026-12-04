# lang-ass

Standalone desktop language assistant.

## Language

**Mode**: A developer-maintained assistant capability, such as Text-to-Text or Text-to-Audio.

**Prompt**: A saved instruction associated with one Mode.

**One-off instruction**: An instruction for a single request in the chosen Mode, not a saved Prompt or conversation.

**Request**: A single submission of input and a Prompt or one-off instruction for processing in one Mode.

**Replacement target**: The original editable selection eligible to receive the result of its request. Captured text alone does not identify a replacement target.

**Controlled clipboard workflow**: The current KDE Wayland workflow that captures text through the clipboard and may deliver a text result to the currently focused field without a verified replacement target.

**Provider**: A source of text generation or speech synthesis for the assistant.

**Model reference**: The text identifier for a downloadable model artifact or the repository that offers it.
_Avoid_: Model string

**Model inventory**: The set of model artifacts installed and managed by the assistant, whether or not selected for processing.
