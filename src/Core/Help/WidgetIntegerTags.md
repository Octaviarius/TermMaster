# Integer tags (`integerTags`)

Enter a number and choose **Add**. Each accepted number appears as a removable tag. Use the cross on a tag to remove it. In this example, try adding 921600, then try adding it again. The editor prevents duplicates.

**Schema type**  `array` of integers. Set `items.minimum` and `items.maximum` for the input range and `maxItems` for the list size. The editor defaults to 1 through 2147483647 and 256 entries. Set `uniqueItems: true` to validate stored lists as well.

## Widget options

| Option | Effect |
| --- | --- |
| `placeholder` | Prompt inside the entry box. Defaults to Add number. |
| `fullWidth` | Span the entire row when true. |

## Where to use it

In **Workspace settings** open **Connections → Serial Port** to edit real baud rate suggestions. The preview here changes only its own draft.

The **YAML** tab shows how Termaster builds this settings form. The serial plugin uses `Resources/WorkspaceSettings.yaml` for the actual field. No file is needed to edit speeds. The Lineflow property builders do not expose this list editor.

## Related topics

- [Widget catalogue](help:developer.widgets)
- [Application editors](help:developer.widgets.plugins)
