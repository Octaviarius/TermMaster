# Conditional properties

`selector.is_(value)` creates a declarative equality condition. Declare the
selector before referring to it. It must be unconditional with at least two
string choices, or an Enum with string scalar values. All conditional fields in
one class must use that same selector. The compared value must be a valid choice.

The SDK generates Draft 7 `oneOf` branches. Numeric selectors, multiple independent
selectors, nested conditions and computed visibility are unsupported. Use handler
logic for runtime decisions. Hidden configuration is retained; all defaults and
supplied values remain typed and validated. Inactive properties are not deleted
or changed to None. Switching to plain mode preserves Prefix but stops using it.

```python
from termaster import Processor, Property, Input, Output, handles

class Codeflow(Processor):
    mode = Property(str, default="fixed", choices=["fixed", "plain"], variantTitles={"fixed": "Fixed prefix", "plain": "Pass through"})
    prefix = Property(str, default="RX:", when=mode.is_("fixed"), description="Used only in fixed mode")
    incoming = Input()
    outgoing = Output()

    @handles(incoming, output=outgoing)
    def process(self, data):
        if self.mode == "fixed":
            return self.prefix.encode("utf-8") + data
        return data
```

## Related topics

- [Property metadata](help:processing.codeflow.properties) — Editor selection
